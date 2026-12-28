#include "tui.hpp"

#include "../support/ansi.hpp"
#include "janet_runtime.hpp"
#include "package_manager.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

namespace {

struct TermGuard {
  termios orig{};
  bool active = false;
  TermGuard() {
    if (!::isatty(STDIN_FILENO)) return;
    if (::tcgetattr(STDIN_FILENO, &orig) != 0) return;
    termios raw = orig;
    raw.c_lflag &= static_cast<tcflag_t>(~(ECHO | ICANON | ISIG | IEXTEN));
    raw.c_iflag &= static_cast<tcflag_t>(~(IXON | ICRNL | BRKINT | INPCK | ISTRIP));
    raw.c_cflag |= CS8;
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (::tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == 0) {
      active = true;
      const char *enter = ansi::alt_screen_on;
      std::fwrite(enter, 1, std::char_traits<char>::length(enter), stderr);
      std::fflush(stderr);
    }
  }
  ~TermGuard() {
    if (active) {
      const char *leave = ansi::alt_screen_off;
      std::fwrite(leave, 1, std::char_traits<char>::length(leave), stderr);
      std::fflush(stderr);
      ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig);
    }
  }
};

std::pair<int, int> term_size() {
  winsize ws{};
  if (::ioctl(STDERR_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0)
    return {ws.ws_row, ws.ws_col};
  return {24, 80};
}

void write_frame(const std::string &buf) {
  std::fwrite(buf.data(), 1, buf.size(), stderr);
  std::fflush(stderr);
}

int read_byte_raw() {
  unsigned char ch = 0;
  if (::read(STDIN_FILENO, &ch, 1) <= 0) return -1;
  return ch;
}

enum class Key {
  None, Up, Down, Enter, Escape, Backspace, Space, Tab, CtrlC, Char
};

struct KeyEvent {
  Key key = Key::None;
  char ch = 0;
};

KeyEvent read_key() {
  const int c = read_byte_raw();
  if (c < 0) return {Key::Escape, 0};
  if (c == 3) return {Key::CtrlC, 0};
  if (c == '\r' || c == '\n') return {Key::Enter, 0};
  if (c == 127 || c == 8) return {Key::Backspace, 0};
  if (c == '\t') return {Key::Tab, 0};
  if (c == ' ') return {Key::Space, ' '};
  if (c == 0x1b) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    timeval tv{0, 25000};
    if (::select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) <= 0)
      return {Key::Escape, 0};
    const int b1 = read_byte_raw();
    if (b1 != '[' && b1 != 'O') return {Key::Escape, 0};
    const int b2 = read_byte_raw();
    if (b2 == 'A') return {Key::Up, 0};
    if (b2 == 'B') return {Key::Down, 0};
    return {Key::None, 0};
  }
  if (c >= 0x20 && c < 0x7f) return {Key::Char, static_cast<char>(c)};
  return {Key::None, 0};
}

bool icontains(const std::string &haystack, const std::string &needle) {
  if (needle.empty()) return true;
  auto to_lower = [](std::string s) {
    for (char &ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
  };
  return to_lower(haystack).find(to_lower(needle)) != std::string::npos;
}

std::string clip(const std::string &s, int max_cols) {
  if (max_cols <= 0) return {};
  if (static_cast<int>(s.size()) <= max_cols) return s;
  if (max_cols <= 3) return s.substr(0, static_cast<size_t>(max_cols));
  return s.substr(0, static_cast<size_t>(max_cols - 3)) + "...";
}

std::string clip_ansi(const std::string &s, int max_cols) {
  if (max_cols <= 0) return {};
  std::string out;
  int visible = 0;
  for (size_t i = 0; i < s.size();) {
    if (s[i] == 0x1b && i + 1 < s.size() && s[i + 1] == '[') {
      size_t end = i + 2;
      while (end < s.size() && !(s[end] >= '@' && s[end] <= '~')) ++end;
      if (end < s.size()) {
        out.append(s, i, end - i + 1);
        i = end + 1;
        continue;
      }
    }
    if (visible >= max_cols) break;
    out.push_back(s[i++]);
    ++visible;
  }
  out += ansi::reset;
  return out;
}

void move_to(std::string &out, int row, int col) {
  out += ansi::move_to(row, col);
}

ThemeColors tui_theme() {
  return janet_theme_colors(load_package_state().active_theme);
}

void draw_header(std::string &out, const std::string &title, const std::string &subtitle, int cols) {
  const ThemeColors t = tui_theme();
  const std::string title_color = t.prompt.empty() ? "" : t.prompt;
  const std::string muted_color = t.suggestion.empty() ? "" : t.suggestion;
  const std::string rst = title_color.empty() && muted_color.empty() ? "" : ansi::reset;
  out += ansi::clear_screen;
  out += title_color + clip(title, cols) + rst;
  if (!subtitle.empty()) {
    move_to(out, 2, 1);
    out += muted_color + clip(subtitle, cols) + rst;
  }
}

void draw_footer(std::string &out, int rows, int cols, const std::string &status, const std::string &hints) {
  const ThemeColors t = tui_theme();
  const std::string warn_color = t.invalid_command.empty() ? "" : t.invalid_command;
  const std::string rst = warn_color.empty() ? "" : ansi::reset;
  if (!status.empty()) {
    move_to(out, rows - 1, 1);
    out += warn_color + clip(status, cols) + rst;
  }
  move_to(out, rows, 1);
  out += std::string(ansi::reverse) + clip(" " + hints + std::string(static_cast<size_t>(std::max(0, cols)), ' '), cols) + ansi::reset;
}

} // namespace

int run_theme_tui() {
  if (!::isatty(STDIN_FILENO)) {
    std::cerr << "dax theme: interactive terminal required\n";
    return 1;
  }
  TermGuard term;
  auto themes = janet_available_themes();
  if (themes.empty()) return 1;
  std::string active = load_package_state().active_theme;
  size_t selected = 0;
  for (size_t i = 0; i < themes.size(); ++i) {
    if (themes[i].name == active) { selected = i; break; }
  }
  std::string filter;
  bool filtering = false;
  std::string status_msg;

  while (true) {
    std::vector<size_t> visible;
    for (size_t i = 0; i < themes.size(); ++i) {
      if (icontains(themes[i].name, filter) || icontains(themes[i].description, filter))
        visible.push_back(i);
    }
    if (visible.empty()) selected = 0;
    else if (selected >= visible.size()) selected = visible.size() - 1;

    auto [rows, cols] = term_size();
    const bool narrow = cols < 60;
    const int list_width = narrow ? std::max(10, cols) : std::max(22, std::min(34, cols / 3));
    const int list_top = 4;
    const int list_height = narrow ? std::max(3, rows - 13) : std::max(1, rows - 6);
    const int preview_row = narrow ? (list_top + list_height + 1) : list_top;
    const int preview_col = narrow ? 1 : (list_width + 3);
    const int preview_w = narrow ? std::max(10, cols) : std::max(10, cols - preview_col);

    std::string out;
    draw_header(out, "Dax Theme Selector",
                filtering ? ("/" + filter + "_") : "Select a theme to preview and apply immediately", cols);

    size_t scroll = 0;
    if (selected >= static_cast<size_t>(list_height))
      scroll = selected - static_cast<size_t>(list_height) + 1;

    for (int i = 0; i < list_height && scroll + static_cast<size_t>(i) < visible.size(); ++i) {
      const auto &t = themes[visible[scroll + static_cast<size_t>(i)]];
      const bool is_sel = (scroll + static_cast<size_t>(i) == selected);
      const bool is_active = (t.name == active);
      move_to(out, list_top + i, 1);
      std::string label = std::string(is_active ? "● " : "  ") + t.name;
      label = clip(label, list_width);
      if (is_sel) out += "\033[7m" + label + "\033[0m";
      else out += label;
    }

    // Live preview pane
    if (!visible.empty() && preview_row + 4 < rows) {
      const auto &t = themes[visible[selected]];
      const std::string rst = ansi::reset;
      move_to(out, preview_row, preview_col);
      out += std::string(ansi::bold) + clip(t.name, preview_w) + rst;
      move_to(out, preview_row + 1, preview_col);
      out += std::string(ansi::dim) + clip(t.description.empty() ? "Custom theme" : t.description, preview_w) + rst;

      const std::string sample1 = t.prompt + "project" + rst + " " + t.git_branch + "[main]" + rst + " > " +
                                  t.valid_command + "git" + rst + " status" +
                                  t.suggestion + " --short" + rst;
      const std::string sample2 = t.prompt + "project" + rst + " " + t.git_branch + "[main]" + rst + " > " +
                                  t.invalid_command + "not-a-cmd" + rst;
      move_to(out, preview_row + 3, preview_col);
      out += clip_ansi(sample1, preview_w);
      move_to(out, preview_row + 4, preview_col);
      out += clip_ansi(sample2, preview_w);
      if (preview_row + 6 < rows - 1) {
        move_to(out, preview_row + 6, preview_col);
        out += std::string(ansi::dim) + clip("Palette: prompt / branch / valid / invalid / suggestion", preview_w) + rst;
      }
    }

    draw_footer(out, rows, cols, status_msg,
                filtering ? "Type to filter | Enter done | Esc clear"
                          : "j/k or Up/Down move | / filter | Enter apply | q quit");
    write_frame(out);

    const KeyEvent ev = read_key();
    status_msg.clear();
    if (ev.key == Key::CtrlC) return 0;
    if (filtering) {
      if (ev.key == Key::Escape) { filter.clear(); filtering = false; selected = 0; }
      else if (ev.key == Key::Enter) { filtering = false; }
      else if (ev.key == Key::Backspace) { if (!filter.empty()) filter.pop_back(); selected = 0; }
      else if (ev.key == Key::Char || ev.key == Key::Space) { filter.push_back(ev.ch); selected = 0; }
      continue;
    }
    if (ev.key == Key::Escape || (ev.key == Key::Char && ev.ch == 'q')) return 0;
    if (ev.key == Key::Up || (ev.key == Key::Char && ev.ch == 'k')) {
      if (selected > 0) --selected;
    } else if (ev.key == Key::Down || (ev.key == Key::Char && ev.ch == 'j')) {
      if (!visible.empty() && selected + 1 < visible.size()) ++selected;
    } else if (ev.key == Key::Char && ev.ch == '/') {
      filtering = true;
    } else if (ev.key == Key::Enter && !visible.empty()) {
      const std::string chosen = themes[visible[selected]].name;
      auto res = set_active_theme(chosen);
      if (res.ok) {
        active = chosen;
        return 0;
      }
      status_msg = res.message;
    }
  }
}

int run_addons_tui() {
  if (!::isatty(STDIN_FILENO)) {
    std::cerr << "dax addons: interactive terminal required\n";
    return 1;
  }
  TermGuard term;
  auto packages = list_installed_packages();
  size_t selected = 0;
  std::string status_msg;

  while (true) {
    if (packages.empty()) selected = 0;
    else if (selected >= packages.size()) selected = packages.size() - 1;
    auto [rows, cols] = term_size();
    const int list_width = std::max(24, std::min(38, cols / 2 - 2));
    const int info_col = list_width + 3;
    const int info_w = std::max(10, cols - info_col);

    std::string out;
    draw_header(out, "Dax Installed Add-ons & Themes",
                std::to_string(packages.size()) + " installed in " + dax_packages_dir(), cols);

    const int list_top = 4;
    const int list_height = std::max(1, rows - 6);
    if (packages.empty()) {
      move_to(out, list_top, 1);
      out += "\033[90mNo add-ons installed yet. Run `dax market` or `dax install owner/repo`.\033[0m";
    } else {
      size_t scroll = 0;
      if (selected >= static_cast<size_t>(list_height))
        scroll = selected - static_cast<size_t>(list_height) + 1;
      for (int i = 0; i < list_height && scroll + static_cast<size_t>(i) < packages.size(); ++i) {
        const auto &p = packages[scroll + static_cast<size_t>(i)];
        const bool is_sel = (scroll + static_cast<size_t>(i) == selected);
        std::string label = std::string(p.enabled ? "[x] " : "[ ] ") + p.name + " (" + p.type + ")";
        move_to(out, list_top + i, 1);
        label = clip(label, list_width);
        if (is_sel) out += "\033[7m" + label + "\033[0m";
        else out += label;
      }
      const auto &cur = packages[selected];
      move_to(out, list_top, info_col);
      out += "\033[1m" + clip(cur.name, info_w) + "\033[0m";
      move_to(out, list_top + 1, info_col);
      out += "\033[90m" + clip("Type: " + cur.type + (cur.version.empty() ? "" : "  v" + cur.version), info_w) + "\033[0m";
      if (!cur.author.empty()) {
        move_to(out, list_top + 2, info_col);
        out += clip("Author: " + cur.author, info_w);
      }
      if (!cur.description.empty()) {
        move_to(out, list_top + 4, info_col);
        out += clip(cur.description, info_w);
      }
      if (!cur.repo_url.empty()) {
        move_to(out, list_top + 6, info_col);
        out += "\033[90m" + clip(cur.repo_url, info_w) + "\033[0m";
      }
    }

    draw_footer(out, rows, cols, status_msg,
                "j/k move | Space toggle | u update | U update all | d remove | q quit");
    write_frame(out);

    const KeyEvent ev = read_key();
    status_msg.clear();
    if (ev.key == Key::CtrlC || ev.key == Key::Escape || (ev.key == Key::Char && ev.ch == 'q'))
      return 0;
    if (ev.key == Key::Up || (ev.key == Key::Char && ev.ch == 'k')) {
      if (selected > 0) --selected;
    } else if (ev.key == Key::Down || (ev.key == Key::Char && ev.ch == 'j')) {
      if (!packages.empty() && selected + 1 < packages.size()) ++selected;
    } else if (ev.key == Key::Space && !packages.empty()) {
      const auto &cur = packages[selected];
      status_msg = set_package_enabled(cur.name, !cur.enabled).message;
      packages = list_installed_packages();
    } else if (ev.key == Key::Char && ev.ch == 'u' && !packages.empty()) {
      status_msg = update_package(packages[selected].name).message;
      packages = list_installed_packages();
    } else if (ev.key == Key::Char && ev.ch == 'U') {
      status_msg = update_all_packages().message;
      packages = list_installed_packages();
    } else if (ev.key == Key::Char && ev.ch == 'd' && !packages.empty()) {
      const std::string name = packages[selected].name;
      status_msg = remove_package(name).message;
      packages = list_installed_packages();
    }
  }
}

int run_market_tui() {
  if (!::isatty(STDIN_FILENO)) {
    std::cerr << "dax market: interactive terminal required\n";
    return 1;
  }
  TermGuard term;
  auto items = load_marketplace_items();
  auto refresh_done = std::make_shared<std::atomic<bool>>(false);
  auto refresh_ok = std::make_shared<std::atomic<bool>>(false);
  bool refresh_applied = false;
  std::thread([refresh_done, refresh_ok]() {
    const bool ok = tap_refresh_all().ok;
    refresh_ok->store(ok);
    refresh_done->store(true);
  }).detach();
  size_t selected = 0;
  std::string filter;
  bool filtering = false;
  const std::vector<std::string> type_filters = {"all", "theme", "addon", "completion"};
  size_t type_idx = 0;
  std::string status_msg;

  while (true) {
    const std::string tf = type_filters[type_idx];
    std::vector<size_t> visible;
    for (size_t i = 0; i < items.size(); ++i) {
      const auto &it = items[i];
      if (tf != "all" && it.type != tf) continue;
      bool match = icontains(it.name, filter) || icontains(it.description, filter) ||
                   icontains(it.author, filter) || icontains(it.repo, filter);
      if (!match) {
        for (const auto &tag : it.tags)
          if (icontains(tag, filter)) { match = true; break; }
      }
      if (match) visible.push_back(i);
    }
    if (visible.empty()) selected = 0;
    else if (selected >= visible.size()) selected = visible.size() - 1;

    auto [rows, cols] = term_size();
    const int list_width = std::max(26, std::min(40, cols / 2 - 2));
    const int info_col = list_width + 3;
    const int info_w = std::max(10, cols - info_col);

    std::string out;
    const std::string sub = filtering
        ? ("/" + filter + "_")
        : ("Filter: " + tf + "  |  " + std::to_string(visible.size()) + " package(s)");
    draw_header(out, "Dax Marketplace", sub, cols);

    const int list_top = 4;
    const int list_height = std::max(1, rows - 6);
    if (visible.empty()) {
      move_to(out, list_top, 1);
      out += "\033[90mNo entries found. Press `r` to refresh taps or run `dax tap add owner/repo`.\033[0m";
    } else {
      size_t scroll = 0;
      if (selected >= static_cast<size_t>(list_height))
        scroll = selected - static_cast<size_t>(list_height) + 1;
      for (int i = 0; i < list_height && scroll + static_cast<size_t>(i) < visible.size(); ++i) {
        const auto &it = items[visible[scroll + static_cast<size_t>(i)]];
        const bool is_sel = (scroll + static_cast<size_t>(i) == selected);
        std::string label = it.name + (it.installed ? " [installed]" : " (" + it.type + ")");
        move_to(out, list_top + i, 1);
        label = clip(label, list_width);
        if (is_sel) {
          if (it.installed) out += std::string(ansi::reverse) + ansi::green + label + ansi::reset;
          else out += std::string(ansi::reverse) + label + ansi::reset;
        } else if (it.installed) {
          out += std::string(ansi::green) + label + ansi::reset;
        } else {
          out += label;
        }
      }
      const auto &cur = items[visible[selected]];
      int r = list_top;
      auto next_line = [&](const std::string &text) {
        if (r < rows - 2) {
          move_to(out, r++, info_col);
          out += text;
        }
      };

      const std::string status_badge = cur.installed
          ? (std::string(" ") + ansi::green + "[installed]" + ansi::reset)
          : (std::string(" ") + ansi::dim + "[" + cur.type + "]" + ansi::reset);
      next_line(std::string(ansi::bold) + clip(cur.name, std::max(1, info_w - 12)) + ansi::reset + status_badge);
      next_line(std::string(ansi::dim) + clip(cur.repo, info_w) + ansi::reset);
      ++r;

      if (!cur.description.empty()) {
        // Word-wrap description across multiple rows so long descriptions stay readable.
        std::string remaining = cur.description;
        while (!remaining.empty() && r < rows - 5) {
          if (static_cast<int>(remaining.size()) <= info_w) {
            next_line(remaining);
            break;
          }
          size_t brk = remaining.rfind(' ', static_cast<size_t>(info_w));
          if (brk == std::string::npos || brk == 0) brk = static_cast<size_t>(info_w);
          next_line(remaining.substr(0, brk));
          remaining = remaining.substr(brk);
          while (!remaining.empty() && remaining.front() == ' ') remaining.erase(remaining.begin());
        }
        ++r;
      }

      next_line(std::string("Status: ") +
                (cur.installed ? (std::string(ansi::green) + "Installed" + ansi::reset)
                               : (std::string(ansi::dim) + "Not installed" + ansi::reset)));
      if (!cur.author.empty())
        next_line(clip("Author: " + cur.author, info_w));
      if (!cur.requires_bins.empty()) {
        std::string req_str = "Requires: ";
        for (size_t ri = 0; ri < cur.requires_bins.size(); ++ri) {
          if (ri) req_str += ", ";
          const bool ok = command_exists_in_path(cur.requires_bins[ri]);
          req_str += std::string(ok ? ansi::green : ansi::bold_yellow) +
                     cur.requires_bins[ri] + (ok ? "" : " (missing)") + ansi::reset;
        }
        next_line(req_str);
      }
      if (!cur.tags.empty()) {
        std::string tag_str;
        for (size_t ti = 0; ti < cur.tags.size(); ++ti) {
          if (ti) tag_str += ", ";
          tag_str += cur.tags[ti];
        }
        next_line(std::string(ansi::dim) + clip("Tags: " + tag_str, info_w) + ansi::reset);
      }
      next_line(std::string(ansi::dim) + clip("Tap: " + cur.tap_name, info_w) + ansi::reset);
      ++r;
      if (cur.installed) {
        next_line(std::string(ansi::dim) + clip("Actions: u update | x remove", info_w) + ansi::reset);
      } else {
        next_line(std::string(ansi::dim) + clip("CLI: dax install " + cur.repo, info_w) + ansi::reset);
      }
    }

    draw_footer(out, rows, cols, status_msg,
                filtering ? "Type to search | Enter done | Esc clear"
                          : "j/k move | / search | Tab type | Enter/i install | u update | x remove | r refresh | q quit");
    write_frame(out);

    if (!refresh_applied) {
      if (refresh_done->load()) {
        refresh_applied = true;
        if (refresh_ok->load()) {
          items = load_marketplace_items();
          continue;
        }
      } else {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(STDIN_FILENO, &fds);
        timeval tv{0, 100000};
        if (::select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) <= 0) {
          if (refresh_done->load()) {
            refresh_applied = true;
            if (refresh_ok->load()) items = load_marketplace_items();
          }
          continue;
        }
      }
    }

    const KeyEvent ev = read_key();
    status_msg.clear();
    if (ev.key == Key::CtrlC) return 0;
    if (filtering) {
      if (ev.key == Key::Escape) { filter.clear(); filtering = false; selected = 0; }
      else if (ev.key == Key::Enter) { filtering = false; }
      else if (ev.key == Key::Backspace) { if (!filter.empty()) filter.pop_back(); selected = 0; }
      else if (ev.key == Key::Char || ev.key == Key::Space) { filter.push_back(ev.ch); selected = 0; }
      continue;
    }
    if (ev.key == Key::Escape || (ev.key == Key::Char && ev.ch == 'q')) return 0;
    if (ev.key == Key::Up || (ev.key == Key::Char && ev.ch == 'k')) {
      if (selected > 0) --selected;
    } else if (ev.key == Key::Down || (ev.key == Key::Char && ev.ch == 'j')) {
      if (!visible.empty() && selected + 1 < visible.size()) ++selected;
    } else if (ev.key == Key::Tab) {
      type_idx = (type_idx + 1) % type_filters.size();
      selected = 0;
    } else if (ev.key == Key::Char && ev.ch == '/') {
      filtering = true;
    } else if (ev.key == Key::Char && ev.ch == 'r') {
      status_msg = tap_refresh_all().message;
      items = load_marketplace_items();
    } else if (ev.key == Key::Char && ev.ch == 'u' && !visible.empty()) {
      const auto &cur = items[visible[selected]];
      if (!cur.installed) {
        status_msg = "'" + cur.name + "' is not installed";
      } else {
        status_msg = update_package(cur.name).message;
        items = load_marketplace_items();
      }
    } else if (ev.key == Key::Char && ev.ch == 'x' && !visible.empty()) {
      const auto &cur = items[visible[selected]];
      if (!cur.installed) {
        status_msg = "'" + cur.name + "' is not installed";
      } else {
        std::string confirm_out;
        move_to(confirm_out, rows - 1, 1);
        confirm_out += std::string(ansi::clear_line) + ansi::bold_yellow + "Remove '" +
                       clip(cur.name, cols - 20) + "'? [y/N]: " + ansi::reset;
        write_frame(confirm_out);
        const KeyEvent ans = read_key();
        if (ans.key == Key::Char && (ans.ch == 'y' || ans.ch == 'Y')) {
          status_msg = remove_package(cur.name).message;
          items = load_marketplace_items();
        } else {
          status_msg = "Cancelled";
        }
      }
    } else if ((ev.key == Key::Enter || (ev.key == Key::Char && ev.ch == 'i')) && !visible.empty()) {
      const auto &cur = items[visible[selected]];
      if (cur.installed) {
        status_msg = "'" + cur.name + "' is already installed";
      } else {
        // Explicit confirmation before cloning/running third-party Janet code.
        std::string confirm_out;
        move_to(confirm_out, rows - 1, 1);
        confirm_out += "\033[2K\033[1;33mInstall " + clip(cur.repo, cols - 30) + " (runs Janet)? [y/N]: \033[0m";
        write_frame(confirm_out);
        const KeyEvent ans = read_key();
        if (ans.key == Key::Char && (ans.ch == 'y' || ans.ch == 'Y')) {
          status_msg = install_package(cur.repo, "", true).message;
          items = load_marketplace_items();
        } else {
          status_msg = "Cancelled";
        }
      }
    }
  }
}
