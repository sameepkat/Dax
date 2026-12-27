#include "completion_menu.hpp"
#include "../support/ansi.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

void write_raw(const std::string &text) {
  std::fwrite(text.data(), 1, text.size(), stderr);
  std::fflush(stderr);
}

int read_byte_raw() {
  unsigned char ch = 0;
  if (::read(STDIN_FILENO, &ch, 1) <= 0) return -1;
  return ch;
}

std::string clip_text(const std::string &s, size_t max_len) {
  if (s.size() <= max_len) return s;
  if (max_len <= 3) return s.substr(0, max_len);
  return s.substr(0, max_len - 3) + "...";
}

} // namespace

CompletionMenuItem parse_completion_menu_item(const std::string &raw) {
  const size_t tab = raw.find('\t');
  if (tab == std::string::npos) return {raw, {}};
  return {raw.substr(0, tab), raw.substr(tab + 1)};
}

std::optional<std::string> run_completion_menu(
    const std::vector<CompletionMenuItem> &items,
    int terminal_rows,
    int terminal_cols) {
  if (items.empty()) return std::nullopt;
  if (terminal_cols <= 10) terminal_cols = 80;
  const size_t max_visible = static_cast<size_t>(std::max(1, std::min(10, terminal_rows / 3)));
  size_t selected = 0;
  size_t scroll = 0;
  size_t drawn_lines = 0;

  size_t max_val_len = 0;
  bool has_desc = false;
  for (const auto &it : items) {
    max_val_len = std::max(max_val_len, it.value.size());
    if (!it.description.empty()) has_desc = true;
  }
  const size_t val_col_w = std::min<size_t>(max_val_len, static_cast<size_t>(terminal_cols / 2));

  auto clear_menu = [&]() {
    std::string out = std::string("\r") + ansi::clear_eos;
    if (drawn_lines > 0) {
      out += ansi::cursor_cmd('A', drawn_lines) + "\r" + ansi::clear_eos;
      drawn_lines = 0;
    }
    write_raw(out);
  };

  auto render = [&]() {
    if (selected < scroll) scroll = selected;
    if (selected >= scroll + max_visible) scroll = selected - max_visible + 1;
    std::string out;
    if (drawn_lines > 0)
      out += ansi::cursor_cmd('A', drawn_lines);
    out += std::string("\r") + ansi::clear_eos;
    drawn_lines = 0;
    const size_t end = std::min(items.size(), scroll + max_visible);
    for (size_t i = scroll; i < end; ++i) {
      if (i > scroll) {
        out += "\r\n";
        ++drawn_lines;
      }
      const std::string val = clip_text(items[i].value, val_col_w);
      std::string line = (i == selected ? "> " : "  ") + val;
      if (has_desc && !items[i].description.empty()) {
        const size_t pad = val_col_w > val.size() ? (val_col_w - val.size()) : 0;
        const size_t used = 2 + val.size() + pad + 2;
        if (used + 4 < static_cast<size_t>(terminal_cols)) {
          const std::string desc = clip_text(items[i].description, static_cast<size_t>(terminal_cols) - used);
          line += std::string(pad + 2, ' ') + (i == selected ? desc : std::string(ansi::dim) + desc + ansi::reset);
        }
      }
      if (i == selected)
        out += std::string(ansi::reverse) + line + ansi::reset;
      else
        out += line;
    }
    write_raw(out);
  };

  while (true) {
    render();
    const int ch = read_byte_raw();
    if (ch < 0 || ch == 3 /* Ctrl+C */ || ch == 7 /* Ctrl+G */) {
      clear_menu();
      return std::nullopt;
    }
    if (ch == '\r' || ch == '\n') {
      clear_menu();
      return items[selected].value;
    }
    if (ch == '\t') {
      selected = (selected + 1) % items.size();
      continue;
    }
    if (ch == 0x1b) {
      const int b1 = read_byte_raw();
      if (b1 == '[') {
        const int b2 = read_byte_raw();
        if (b2 == 'A' || b2 == 'Z') { // Up or Shift+Tab
          selected = selected == 0 ? items.size() - 1 : selected - 1;
          continue;
        }
        if (b2 == 'B') { // Down
          selected = (selected + 1) % items.size();
          continue;
        }
      }
      clear_menu();
      return std::nullopt;
    }
  }
}
