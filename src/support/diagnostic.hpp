#pragma once

#include "ansi.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unistd.h>

struct SourceSpan {
  size_t line = 1;
  size_t column = 1;
  size_t begin = 0;
  size_t end = 0;
  bool valid = false;
};

struct DaxDiagnosticError : public std::runtime_error {
  std::string code;
  SourceSpan span;
  std::string label;
  std::string help;

  DaxDiagnosticError(const std::string &message, SourceSpan sp = {},
                     std::string lbl = {}, std::string hlp = {},
                     std::string err_code = {})
      : std::runtime_error(message), code(std::move(err_code)),
        span(std::move(sp)), label(std::move(lbl)), help(std::move(hlp)) {}
};

inline void print_diagnostic(std::ostream &out, const std::string &source,
                             const std::string &message, const SourceSpan &span,
                             const std::string &label = {},
                             const std::string &help = {},
                             const std::string &code = {}) {
  const bool color = ::isatty(STDERR_FILENO) != 0;
  auto c = [&](const char *esc) -> const char * { return color ? esc : ""; };

  if (!code.empty()) {
    out << c(ansi::bold_red) << "Error: " << c(ansi::reset)
        << c(ansi::bold) << code << c(ansi::reset) << "\n\n";
  }
  out << "  " << c(ansi::bold_red) << "x " << c(ansi::reset)
      << message << "\n";

  if (span.valid && !source.empty()) {
    // Extract the target source line (1-indexed).
    size_t cur_line = 1;
    size_t line_start = 0;
    while (cur_line < span.line && line_start < source.size()) {
      const size_t nl = source.find('\n', line_start);
      if (nl == std::string::npos) {
        line_start = source.size();
        break;
      }
      line_start = nl + 1;
      ++cur_line;
    }
    size_t line_end = source.find('\n', line_start);
    if (line_end == std::string::npos) line_end = source.size();
    const std::string line_text = source.substr(line_start, line_end - line_start);

    const std::string ln_str = std::to_string(span.line);
    const std::string gutter_pad(ln_str.size(), ' ');
    const size_t col0 = span.column > 0 ? span.column - 1 : 0;
    size_t caret_len = 1;
    if (span.end > span.begin) {
      caret_len = span.end - span.begin;
    }
    const size_t max_len = line_text.size() > col0 ? line_text.size() - col0 : 1;
    caret_len = std::clamp<size_t>(caret_len, 1, std::max<size_t>(max_len, 1));

    out << "   " << gutter_pad << c(ansi::cyan) << ",-[line " << span.line
        << ", col " << span.column << "]" << c(ansi::reset) << "\n";
    out << " " << c(ansi::cyan) << ln_str << " | " << c(ansi::reset)
        << line_text << "\n";
    out << " " << gutter_pad << c(ansi::cyan) << " : " << c(ansi::reset)
        << std::string(col0, ' ')
        << c(ansi::bold_red) << std::string(caret_len, '^') << c(ansi::reset);
    if (!label.empty()) {
      out << " " << c(ansi::bold_red) << label << c(ansi::reset);
    }
    out << "\n";
    out << "   " << gutter_pad << c(ansi::cyan) << "`----" << c(ansi::reset) << "\n";
  }

  if (!help.empty()) {
    out << "  " << c(ansi::cyan) << "help: " << c(ansi::reset) << help << "\n";
  }
}

#include <cstdlib>
#include <dirent.h>
#include <sstream>
#include <vector>

inline size_t dax_edit_distance(const std::string &a, const std::string &b, size_t max_dist = 2) {
  if (a.size() > b.size() + max_dist || b.size() > a.size() + max_dist) return max_dist + 1;
  std::vector<size_t> prev2(b.size() + 1), prev(b.size() + 1), cur(b.size() + 1);
  for (size_t j = 0; j <= b.size(); ++j) prev[j] = j;
  for (size_t i = 1; i <= a.size(); ++i) {
    cur[0] = i;
    size_t row_min = cur[0];
    for (size_t j = 1; j <= b.size(); ++j) {
      const size_t cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
      cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
      if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
        cur[j] = std::min(cur[j], prev2[j - 2] + 1);
      }
      row_min = std::min(row_min, cur[j]);
    }
    if (row_min > max_dist) return max_dist + 1;
    prev2.swap(prev);
    prev.swap(cur);
  }
  return prev[b.size()];
}

inline std::string suggest_similar_command(const std::string &cmd) {
  if (cmd.empty() || cmd.size() > 64 || cmd.find('/') != std::string::npos) return {};
  static const char *const kBuiltins[] = {
      "cd", "pwd", "echo", "printf", "export", "unset", "alias", "unalias",
      "source", "eval", "exec", "exit", "return", "read", "set", "shopt",
      "declare", "local", "readonly", "typeset", "shift", "history", "jobs",
      "fg", "bg", "wait", "kill", "trap", "true", "false", "test", "type",
      "command", "builtin", "hash", "pushd", "popd", "dirs", "umask", "dax",
  };
  const size_t max_dist = (cmd.size() <= 3) ? 1 : 2;
  std::string best;
  size_t best_dist = max_dist + 1;

  auto consider = [&](const std::string &cand) {
    if (cand == cmd || cand.empty()) return;
    const size_t d = dax_edit_distance(cmd, cand, max_dist);
    if (d < best_dist) {
      best_dist = d;
      best = cand;
    }
  };

  for (const char *b : kBuiltins) consider(b);

  if (const char *path_env = std::getenv("PATH")) {
    std::stringstream ss(path_env);
    std::string dir;
    size_t scanned = 0;
    while (std::getline(ss, dir, ':') && scanned < 2000) {
      if (dir.empty()) dir = ".";
      DIR *dp = ::opendir(dir.c_str());
      if (!dp) continue;
      while (dirent *ent = ::readdir(dp)) {
        if (++scanned >= 2000) break;
        if (ent->d_name[0] == '.') continue;
        consider(ent->d_name);
      }
      ::closedir(dp);
    }
  }
  return best;
}
