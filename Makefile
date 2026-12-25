# =============================================================================
# Toolchain, Version & Flags
# =============================================================================
VERSION  ?= $(shell cat VERSION 2>/dev/null || echo development)
CXXFLAGS += -Wall -Wextra -std=c++17

DAX_INCLUDES = -Ivendor/janet -Ibuild/include -Ibuild \
	-Isrc/app -Isrc/shell -Isrc/syntax -Isrc/execution \
	-Isrc/builtins -Isrc/interactive -Isrc/janet -Isrc/packages -Isrc/support

# =============================================================================
# Sources & Output Paths
# =============================================================================
TARGET    = dax
SRC       = $(shell find src -type f -name '*.cpp' -print | sort)
OBJ       = $(patsubst %.cpp, build/%.o, $(SRC))
DEP       = $(OBJ:.o=.d)
JANET_OBJ = build/janet.o

LINK_CONFIG_KEY   = $(shell printf '%s\n' '$(CC)' '$(CPPFLAGS)' '$(CFLAGS)' '$(LDFLAGS)' | cksum | cut -d ' ' -f1)
LINK_CONFIG_STAMP = build/link-libs.config-$(LINK_CONFIG_KEY)

# Install directories
PREFIX ?= /usr
BINDIR  = $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man

$(shell mkdir -p build)

# =============================================================================
# Primary Target
# =============================================================================
$(TARGET): $(OBJ) $(JANET_OBJ) build/readline/libreadline.a build/link-libs
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $(TARGET) $(OBJ) $(JANET_OBJ) build/readline/libreadline.a \
		$$(sed -n 's/^TERMCAP_LIB = //p' build/readline/Makefile) \
		$$(cat build/link-libs) $(LDLIBS)

# =============================================================================
# System Link Library Probes
# =============================================================================
$(LINK_CONFIG_STAMP):
	@mkdir -p build
	@rm -f build/link-libs.config-*
	@touch $@

build/link-libs: $(LINK_CONFIG_STAMP)
	@set -eu; \
	 tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/dax-link.XXXXXXXX"); \
	 trap 'rm -rf "$$tmp"' EXIT HUP INT TERM; \
	 libs=; \
	 probe() { \
	   code=$$1; lib=$$2; \
	   printf '%b\n' "$$code" > "$$tmp/test.c"; \
	   if $(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) "$$tmp/test.c" $$libs -o "$$tmp/test" >/dev/null 2>&1; then return; fi; \
	   if $(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) "$$tmp/test.c" $$libs "$$lib" -o "$$tmp/test" >/dev/null 2>&1; then libs="$$libs $$lib"; \
	   else echo "Could not link required system function with $$lib" >&2; exit 1; fi; \
	 }; \
	 probe '#include <math.h>\nint main(void) { volatile double x = 2.0; return floor(x) != 2.0; }' -lm; \
	 probe '#include <pthread.h>\nint main(void) { pthread_t t = pthread_self(); return pthread_equal(t, t) == 0; }' -lpthread; \
	 probe '#include <time.h>\nint main(void) { struct timespec t; return clock_gettime(CLOCK_REALTIME, &t); }' -lrt; \
	 probe '#include <dlfcn.h>\nint main(void) { return dlopen(0, RTLD_LAZY) == 0; }' -ldl; \
	 printf '%s\n' "$$libs" > $@.tmp; \
	 if ! cmp -s $@.tmp $@; then mv $@.tmp $@; else rm $@.tmp; touch $@; fi

# =============================================================================
# Vendored Dependencies (GNU Readline & Janet)
# =============================================================================
build/readline/Makefile: vendor/readline/configure
	@mkdir -p build/readline build/include
	ln -sfn ../../vendor/readline build/include/readline
	cd build/readline && CC='$(CC)' CFLAGS='$(CFLAGS)' CPPFLAGS='$(CPPFLAGS)' LDFLAGS='$(LDFLAGS)' \
		../../vendor/readline/configure --disable-shared --with-curses

build/readline/libreadline.a: build/readline/Makefile
	$(MAKE) -C build/readline static

build/janet.o: vendor/janet/janet.c vendor/janet/janet.h
	$(CC) $(DAX_INCLUDES) $(CPPFLAGS) $(CFLAGS) -w -std=c99 -fPIC -c vendor/janet/janet.c -o $@

# =============================================================================
# Build Rules
# =============================================================================
$(OBJ): | build/readline/Makefile

build/version.hpp: FORCE
	@mkdir -p build
	@printf '#pragma once\n#define DAX_VERSION "%s"\n' "$(VERSION)" > $@.tmp
	@if ! cmp -s $@.tmp $@; then mv $@.tmp $@; else rm $@.tmp; fi

build/src/app/main.o: build/version.hpp
build/src/builtins/builtins.o: build/version.hpp

build/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(DAX_INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

# =============================================================================
# Tests
# =============================================================================
build/pattern-match-test: tests/unit/pattern_match.cpp src/support/pattern_match.cpp src/support/pattern_match.hpp
	@mkdir -p build
	$(CXX) $(DAX_INCLUDES) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) -o $@ \
		tests/unit/pattern_match.cpp src/support/pattern_match.cpp $(LDLIBS)

test: $(TARGET) build/pattern-match-test
	@./tests/run.sh ./$(TARGET)

# =============================================================================
# Install, Uninstall & Clean
# =============================================================================
install: $(TARGET)
	mkdir -p $(DESTDIR)$(BINDIR) $(DESTDIR)$(MANDIR)/man1 $(DESTDIR)$(PREFIX)/share/dax/completions
	install -m 755 $(TARGET) $(DESTDIR)$(BINDIR)/$(TARGET)
	install -m 644 man/dax.1 $(DESTDIR)$(MANDIR)/man1/dax.1
	install -m 644 completions/*.janet $(DESTDIR)$(PREFIX)/share/dax/completions/

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/$(TARGET) $(DESTDIR)$(MANDIR)/man1/dax.1
	rm -rf $(DESTDIR)$(PREFIX)/share/dax/completions

clean:
	rm -f $(TARGET) $(OBJ) $(DEP) $(JANET_OBJ)
	rm -rf build/readline build/include/readline
	rm -f build/link-libs build/link-libs.tmp build/link-libs.config-*
	rm -f build/pattern-match-test

-include $(DEP)

.PHONY: clean install uninstall test FORCE
FORCE:
