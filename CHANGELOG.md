# Changelog

All notable changes to Dax are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- `.github/workflows/release-deb.yml` to build and attach `dax-shell_<version>_amd64.deb` on every GitHub Release.
- Community health files: `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, `SECURITY.md`, `CHANGELOG.md`, and GitHub issue/PR templates.

### Changed
- Removed macOS from `.github/workflows/portable-build.yml` so CI runs cleanly on `ubuntu-latest`.

## [2.2.0] - 2026-12-25

### Added
- MkDocs Material documentation site under `docs/` with GitHub Pages deployment at `https://dax.nascentlab.dev/`.
- `mkdocs` and `mkdocs-material` in the Nix `devShell` (`flake.nix`).
- `passthru.shellPath = "/bin/dax"` in `flake.nix` for seamless NixOS default-shell setup.
- `~/` → `$HOME/` expansion in `cd` / `pushd` directory completion.
- Shared C++17 ANSI escape header `src/support/ansi.hpp`.
- GitHub Actions concurrency group in `portable-build.yml` to cancel outdated runs.

### Fixed
- Query live terminal dimensions via `ioctl(TIOCGWINSZ)` in `dax_redisplay()` so split panes and narrow windows wrap and overwrite properly.
- Bounded `os.waitpid` loops in interactive PTY tests (`completions.py`, `multiline_edit.py`, `fuzzy_history.py`, `tui_packages.py`).
- Skipped Linux Landlock confinement assertions in `smoke.dax` when Landlock is unavailable.
- Updated `dax --version` check in `smoke.dax` to read from `VERSION`.

## [2.1.0] - 2026-12-23

### Added
- Externalized Janet completions (`completions/git.janet`, `docker.janet`, `pacman.janet`, `systemctl.janet`) with `DAX_COMPLETIONS_DIR` override.
- Unified `VERSION` file used by `Makefile` and `flake.nix`.
- Prompt and keybinding Janet APIs (`dax/set-prompt-format`, `dax/set-continuation-prompt`, `dax/bind-key`).
- Extended `ThemeColors` palette and 19 built-in themes.
- Interactive TUIs (`dax theme`, `dax addons`, `dax market`) and decentralized GitHub tap/marketplace support.
- Portable `man/dax.1` manual page.

## [2.0.0]

### Added
- Interactive editing with syntax highlighting, ghost history autosuggestions, fuzzy history search (`Ctrl+R`), and multi-line editing.
- Embedded Janet scripting runtime with Landlock/seccomp confined session APIs.
- Nix flake (`flake.nix`) and AUR `PKGBUILD` with automated release publishing.
