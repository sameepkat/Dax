#include "fuzzy_history.hpp"
#include "../support/ansi.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <unistd.h>
#include <vector>

namespace {

char lower_ascii(char ch) {
  return static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
}

bool is_boundary(char ch) {
  return ch == ' ' || ch == '\t' || ch == '/' || ch == '-' || ch == '_' || ch == '.';
}

// Returns >= 0 on match, -1 on no match.
int fuzzy_score(const std::string &candidate, const std::string &query) {
  if (query.empty()) return 1;
  std::string lc_cand, lc_query;
  lc_cand.reserve(candidate.size());
  lc_query.reserve(query.size());
  for (char ch : candidate) lc_cand.push_back(lower_ascii(ch));
  for (char ch : query) lc_query.push_back(lower_ascii(ch));

  int score = 0;
  if (lc_cand.find(lc_query) != std::string::npos)
    score += 40;

  size_t qi = 0;
  int streak = 0;
  for (size_t ci = 0; ci < lc_cand.size() && qi < lc_query.size(); ++ci) {
    if (lc_cand[ci] == lc_query[qi]) {
      score += 10;
      if (ci == 0 || is_boundary(candidate[ci - 1]))
        score += 12;
      if (streak > 0)
        score += 8 * streak;
      ++streak;
      ++qi;
    } else {
      streak = 0;
    }
  }
  if (qi < lc_query.size()) return -1;
  // Slightly prefer shorter, tighter matches.
  score -= static_cast<int>(candidate.size() / 16);
  return score;
}

std::string single_line_preview(const std::string &text, size_t max_cols) {
  std::string out;
  out.reserve(std::min(text.size(), max_cols));
  for (char ch : text) {
    if (out.size() + 1 >= max_cols) break;
    if (ch == '\n' || ch == '\r' || ch == '\t') out.push_back(' ');
    else if (static_cast<unsigned char>(ch) >= 0x20 && ch != 0x7f) out.push_back(ch);
  }
  return out;
}

int read_byte() {
  unsigned char ch = 0;
  const ssize_t n = ::read(STDIN_FILENO, &ch, 1);
  if (n <= 0) return -1;
  return ch;
}

void write_str(const std::string &s) {
  std::fwrite(s.data(), 1, s.size(), stderr);
  std::fflush(stderr);
}

} // namespace

std::vector<FuzzyMatch> fuzzy_filter_history(
    const std::deque<std::string> &history,
    const std::string &query,
    size_t max_results) {
  std::unordered_set<std::string> seen;
  std::vector<FuzzyMatch> scored;
  int recency = 0;
  // Iterate newest-first to deduplicate keeping the most recent occurrence.
  for (auto it = history.rbegin(); it != history.rend(); ++it, ++recency) {
    if (it->empty()) continue;
    if (!seen.insert(*it).second) continue;
    int s = fuzzy_score(*it, query);
    if (s < 0) continue;
    // Small recency boost for tie-breaking.
    if (recency < 100) s += (100 - recency) / 20;
    scored.push_back({*it, s});
  }
  std::stable_sort(scored.begin(), scored.end(),
                   [](const FuzzyMatch &a, const FuzzyMatch &b) {
                     return a.score > b.score;
                   });
  if (scored.size() > max_results)
    scored.resize(max_results);
  return scored;
}

namespace {

std::string history_meta_path() {
  if (const char *xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg)
    return std::string(xdg) + "/dax/history_meta.tsv";
  if (const char *home = std::getenv("HOME"); home && *home)
    return std::string(home) + "/.local/share/dax/history_meta.tsv";
  return {};
}

std::string escape_tsv(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  for (char ch : s) {
    if (ch == '\\') out += "\\\\";
    else if (ch == '\t') out += "\\t";
    else if (ch == '\n') out += "\\n";
    else if (ch == '\r') out += "\\r";
    else out += ch;
  }
  return out;
}

std::string unescape_tsv(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\\' && i + 1 < s.size()) {
      ++i;
      if (s[i] == 't') out += '\t';
      else if (s[i] == 'n') out += '\n';
      else if (s[i] == 'r') out += '\r';
      else out += s[i];
    } else {
      out += s[i];
    }
  }
  return out;
}

struct HistoryMeta {
  int exit_code = 0;
  long long duration_ms = 0;
  std::string cwd;
};

std::unordered_map<std::string, HistoryMeta> load_history_metadata() {
  std::unordered_map<std::string, HistoryMeta> meta;
  const std::string path = history_meta_path();
  if (path.empty()) return meta;
  std::ifstream in(path);
  if (!in) return meta;
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream iss(line);
    std::string ts, code_s, dur_s, cwd, cmd;
    if (!std::getline(iss, ts, '\t') ||
        !std::getline(iss, code_s, '\t') ||
        !std::getline(iss, dur_s, '\t') ||
        !std::getline(iss, cwd, '\t') ||
        !std::getline(iss, cmd)) {
      continue;
    }
    HistoryMeta m;
    m.exit_code = std::atoi(code_s.c_str());
    m.duration_ms = std::atoll(dur_s.c_str());
    m.cwd = unescape_tsv(cwd);
    meta[unescape_tsv(cmd)] = std::move(m);
  }
  return meta;
}

std::string format_meta_hint(const HistoryMeta &m) {
  std::string dir = m.cwd;
  if (const char *home = std::getenv("HOME"); home && *home) {
    const std::string h(home);
    if (dir.rfind(h, 0) == 0) dir = "~" + dir.substr(h.size());
  }
  std::ostringstream oss;
  if (!dir.empty()) oss << dir << " | ";
  if (m.duration_ms >= 1000) {
    oss.setf(std::ios::fixed);
    oss.precision(1);
    oss << (static_cast<double>(m.duration_ms) / 1000.0) << "s | ";
  } else {
    oss << m.duration_ms << "ms | ";
  }
  oss << "exit " << m.exit_code;
  return oss.str();
}

} // namespace

void record_history_metadata(
    const std::string &command,
    int exit_code,
    long long duration_ms) {
  const std::string path = history_meta_path();
  if (path.empty() || command.empty()) return;
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
  std::ofstream out(path, std::ios::app);
  if (!out) return;
  char cwd_buf[4096] = {};
  const std::string cwd = ::getcwd(cwd_buf, sizeof(cwd_buf)) ? cwd_buf : "";
  out << std::time(nullptr) << '\t'
      << exit_code << '\t'
      << duration_ms << '\t'
      << escape_tsv(cwd) << '\t'
      << escape_tsv(command) << '\n';
}

std::optional<std::string> run_fuzzy_history_search(
    const std::deque<std::string> &history,
    const std::string &initial_query,
    int terminal_rows,
    int terminal_cols) {
  if (terminal_cols <= 10) terminal_cols = 80;
  const size_t max_items = static_cast<size_t>(std::max(1, std::min(8, terminal_rows / 3)));
  const auto meta_map = load_history_metadata();
  std::string query = initial_query;
  size_t selected = 0;
  size_t drawn_lines = 0;

  auto clear_picker = [&]() {
    std::string out = std::string("\r") + ansi::clear_eos;
    if (drawn_lines > 0) {
      out += ansi::cursor_cmd('A', drawn_lines) + "\r" + ansi::clear_eos;
      drawn_lines = 0;
    }
    write_str(out);
  };

  auto render = [&](const std::vector<FuzzyMatch> &matches) {
    std::string out;
    if (drawn_lines > 0)
      out += ansi::cursor_cmd('A', drawn_lines);
    out += std::string("\r") + ansi::clear_eos;
    out += std::string(ansi::bold_cyan) + "history>" + ansi::reset + " " + single_line_preview(query, static_cast<size_t>(terminal_cols - 10));
    drawn_lines = 0;
    for (size_t i = 0; i < matches.size(); ++i) {
      out += "\r\n";
      ++drawn_lines;
      const std::string preview = single_line_preview(matches[i].text, static_cast<size_t>(terminal_cols - 4));
      if (i == selected) {
        std::string line = "> " + preview;
        auto it = meta_map.find(matches[i].text);
        if (it != meta_map.end()) {
          const std::string hint = "  [" + format_meta_hint(it->second) + "]";
          if (line.size() + hint.size() < static_cast<size_t>(terminal_cols))
            line += hint;
        }
        out += std::string(ansi::reverse) + line + ansi::reset;
      } else {
        out += "  " + preview;
      }
    }
    write_str(out);
  };

  while (true) {
    auto matches = fuzzy_filter_history(history, query, max_items);
    if (matches.empty()) selected = 0;
    else if (selected >= matches.size()) selected = matches.size() - 1;
    render(matches);

    const int ch = read_byte();
    if (ch < 0 || ch == 3 /* Ctrl+C */ || ch == 7 /* Ctrl+G */) {
      clear_picker();
      return std::nullopt;
    }
    if (ch == '\r' || ch == '\n') {
      clear_picker();
      if (matches.empty()) return std::nullopt;
      return matches[selected].text;
    }
    if (ch == 127 || ch == 8 /* Backspace */) {
      if (!query.empty()) {
        query.pop_back();
        selected = 0;
      }
      continue;
    }
    if (ch == 14 /* Ctrl+N */) {
      if (!matches.empty() && selected + 1 < matches.size()) ++selected;
      continue;
    }
    if (ch == 16 /* Ctrl+P */) {
      if (selected > 0) --selected;
      continue;
    }
    if (ch == 0x1b /* ESC */) {
      // Bare Escape cancels; arrow keys navigate.
      fd_set fds;
      FD_ZERO(&fds);
      FD_SET(STDIN_FILENO, &fds);
      timeval tv{0, 25000};
      if (::select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) <= 0) {
        clear_picker();
        return std::nullopt;
      }
      const int b1 = read_byte();
      if (b1 != '[' && b1 != 'O') {
        clear_picker();
        return std::nullopt;
      }
      const int b2 = read_byte();
      if (b2 == 'A') {
        if (selected > 0) --selected;
      } else if (b2 == 'B') {
        if (!matches.empty() && selected + 1 < matches.size()) ++selected;
      }
      continue;
    }
    if (ch >= 0x20 && ch < 0x7f) {
      query.push_back(static_cast<char>(ch));
      selected = 0;
    }
  }
}
