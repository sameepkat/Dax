#include "interactive_shell.hpp"
#include "../support/ansi.hpp"
#include "completions.hpp"
#include "completion_menu.hpp"
#include "fuzzy_history.hpp"
#include "signal_handler.hpp"
#include "shell.hpp"
#include <readline/history.h>
#include "builtins.hpp"
#include "helper.hpp"
#include "janet_runtime.hpp"
#include "shell_state.hpp"
#include "tokenizer.hpp"
#include <algorithm>
#include <cctype>
#include <clocale>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <mutex>
#include <readline/readline.h>
#include <sstream>
#include <string>
#include <sys/ioctl.h>
#include <termios.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
std::vector<std::string> completion_items;
size_t completion_index = 0;
char *quote_completion_filename(char *text, int, char *quote_char) {
  if (quote_char) *quote_char = '\0';
  std::string escaped;
  for (const char ch : std::string(text ? text : "")) {
    if (std::string(" \t\n\\'\"`$&;|<>()[]{}*?!#").find(ch) != std::string::npos)
      escaped += '\\';
    escaped += ch;
  }
  return ::strdup(escaped.c_str());
}

char *dequote_completion_filename(char *text, int) {
  std::string dequoted;
  const std::string value(text ? text : "");
  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '\\' && i + 1 < value.size()) ++i;
    dequoted += value[i];
  }
  return ::strdup(dequoted.c_str());
}

std::string history_entry_for_command(const std::string &command,
                                      bool preserve_newlines) {
  if (preserve_newlines || command.find_first_of("'\"`") != std::string::npos ||
      command.find("<<") != std::string::npos ||
      command.find('#') != std::string::npos)
    return command;
  static const std::vector<std::string> compound_tokens = {
      "if", "then", "elif", "else", "fi", "for", "while", "until",
      "select", "do", "done", "case", "esac", "function", "{", "}", "(", ")"};
  for (const auto &token : tokenize(command)) {
    if (!token.quoted && std::find(compound_tokens.begin(), compound_tokens.end(), token) !=
                             compound_tokens.end())
      return command;
  }
  std::string flattened;
  for (size_t i = 0; i < command.size(); ++i) {
    if (command[i] != '\n') {
      flattened += command[i];
      continue;
    }
    size_t backslashes = 0;
    for (size_t end = flattened.size(); end > 0 && flattened[end - 1] == '\\'; --end)
      ++backslashes;
    if (backslashes % 2 == 1) {
      flattened.pop_back();
      continue;
    }
    size_t previous = flattened.find_last_not_of(" \t");
    const bool separator_already_present = previous != std::string::npos &&
        std::string(";&|<>").find(flattened[previous]) != std::string::npos;
    flattened += separator_already_present ? " " : "; ";
  }
  return flattened;
}

bool renderer_started = false;
bool renderer_has_suggestion = false;
int renderer_suggestion_rows = 0;
int renderer_suggestion_column = 0;
int renderer_suggestion_end_column = 0;
int renderer_suggestion_width = 80;
int renderer_width = 80;
std::string renderer_command_prefix;
std::string renderer_last_line;
bool prompt_timeout_active = false;
bool prompt_timeout_hit = false;
std::chrono::steady_clock::time_point prompt_deadline;
size_t renderer_cursor_row = 0;
size_t renderer_cursor_column = 0;
size_t renderer_input_row = 0;
size_t renderer_input_column = 0;

char *completion_generator(const char *, int state) {
  if (state == 0) completion_index = 0;
  if (completion_index >= completion_items.size()) return nullptr;
  return ::strdup(completion_items[completion_index++].c_str());
}

char **dax_attempted_completion(const char *text, int start, int) {
  const std::string word(text ? text : "");
  const std::string before(rl_line_buffer, static_cast<size_t>(std::max(start, 0)));
  const size_t command_boundary = before.find_last_of(";|&\n");
  std::string command_prefix = command_boundary == std::string::npos
                                   ? before : before.substr(command_boundary + 1);
  const bool command_position = std::all_of(command_prefix.begin(), command_prefix.end(),
      [](unsigned char ch) { return std::isspace(ch); });
  bool variable_name = !word.empty() && word[0] == '$';
  std::string candidate_prefix = variable_name ? word.substr(1) : word;
  std::string directory_prefix;
  if (!command_position && !variable_name) {
    size_t token_start = before.find_last_of(" \t\n;|&");
    const std::string preceding_token = token_start == std::string::npos
        ? before : before.substr(token_start + 1);
    if (preceding_token.find('/') != std::string::npos)
      directory_prefix = preceding_token.substr(0, preceding_token.find_last_of('/') + 1);
  }
  if (!command_position && !variable_name) {
    std::istringstream prior_words(command_prefix);
    std::string command_name;
    while (prior_words >> command_name) {
      if (command_name.find('=') == std::string::npos) break;
      command_name.clear();
    }
    if (!command_name.empty()) {
      std::vector<std::string> words;
      {
        std::istringstream ws(command_prefix);
        std::string w;
        bool skipped_env = true;
        while (ws >> w) {
          if (skipped_env && w.find('=') != std::string::npos) continue;
          skipped_env = false;
          words.push_back(std::move(w));
        }
      }
      const size_t cword = words.size();
      words.push_back(candidate_prefix);

      auto programmable = shell_programmable_completions(command_name, candidate_prefix);
      if (!programmable)
        programmable = janet_complete(command_name, candidate_prefix, words, cword);
      if (!programmable)
        programmable = builtin_context_completions(command_name, candidate_prefix, words, cword);
      if (programmable) {
        completion_items = std::move(*programmable);
        rl_attempted_completion_over = 1;
        if (completion_items.empty()) return nullptr;
        rl_completion_append_character = !shell_last_completion_nospace() &&
            completion_items.size() == 1 &&
            (completion_items.front().empty() || completion_items.front().back() != '/') ? ' ' : '\0';
        return rl_completion_matches(word.c_str(), completion_generator);
      }
    }
  }
  const bool blank_line = command_position && command_prefix.find_first_not_of(" \t\n") == std::string::npos &&
                          word.empty() && command_boundary == std::string::npos;
  if (command_position && !variable_name) {
    const std::string special_key = std::string(1, '\x01') +
                                    (blank_line ? "empty" : "initial");
    auto programmable = shell_programmable_completions(special_key, candidate_prefix);
    if (!programmable && special_key != std::string(1, '\x01') + "default")
      programmable = shell_programmable_completions(std::string(1, '\x01') + "default",
                                                    candidate_prefix);
    if (programmable) {
      completion_items = std::move(*programmable);
      rl_attempted_completion_over = 1;
      if (completion_items.empty()) return nullptr;
      rl_completion_append_character = !shell_last_completion_nospace() &&
          completion_items.size() == 1 &&
          (completion_items.front().empty() || completion_items.front().back() != '/') ? ' ' : '\0';
      return rl_completion_matches(word.c_str(), completion_generator);
    }
  }
  completion_items = shell_completion_candidates(candidate_prefix, command_position,
                                                  variable_name, directory_prefix,
                                                  blank_line);
  if (variable_name)
    for (auto &candidate : completion_items) candidate.insert(candidate.begin(), '$');
  if (!completion_items.empty()) {
    rl_attempted_completion_over = 1;
    if (!variable_name) {
      rl_completer_quote_characters = "\"'";
      rl_filename_quote_characters = " \t\n\\'\"`$&;|<>()[]{}*?!#";
      rl_filename_quoting_function = quote_completion_filename;
      rl_filename_dequoting_function = dequote_completion_filename;
      rl_filename_completion_desired = 1;
    }
    rl_completion_append_character = completion_items.size() == 1 &&
        (completion_items.front().empty() || completion_items.front().back() != '/') ? ' ' : '\0';
    return rl_completion_matches(word.c_str(), completion_generator);
  }
  if (variable_name) {
    rl_attempted_completion_over = 1;
    return nullptr;
  }
  rl_attempted_completion_over = 0;
  return nullptr;
}

std::string current_suggestion() {
  if (!rl_line_buffer || rl_point != rl_end || rl_end <= 0) return {};
  const std::string current(rl_line_buffer, static_cast<size_t>(rl_end));
  const auto &history = History::get_all();
  for (auto it = history.rbegin(); it != history.rend(); ++it) {
    if (it->size() > current.size() && it->compare(0, current.size(), current) == 0)
      return it->substr(current.size());
  }
  return {};
}

bool colors_enabled() {
  return janet_colorscheme() != "no-color" && std::getenv("NO_COLOR") == nullptr;
}

std::string color_code(const char *role) {
  if (!colors_enabled()) return {};
  const ThemeColors theme = janet_theme_colors(janet_colorscheme());
  if (std::strcmp(role, "valid-command") == 0) return theme.valid_command;
  if (std::strcmp(role, "invalid-command") == 0) return theme.invalid_command;
  if (std::strcmp(role, "suggestion") == 0) return theme.suggestion;
  if (std::strcmp(role, "prompt") == 0) return theme.prompt;
  if (std::strcmp(role, "git-branch") == 0) return theme.git_branch;
  if (std::strcmp(role, "flag") == 0) return theme.flag;
  if (std::strcmp(role, "string") == 0) return theme.string_lit;
  if (std::strcmp(role, "operator") == 0) return theme.op;
  if (std::strcmp(role, "comment") == 0) return theme.comment;
  if (std::strcmp(role, "path") == 0) return theme.path;
  return {};
}

struct GitStatusInfo {
  std::string cwd;
  std::string branch;
  bool dirty = false;
  int ahead = 0;
  int behind = 0;
  std::chrono::steady_clock::time_point updated{};
  bool updating = false;
};

std::mutex git_status_mutex;
GitStatusInfo git_status_cache;
long long last_command_duration_ms = -1;

std::string read_git_head_branch_fast(const std::string &start_dir) {
  std::string dir = start_dir;
  for (int depth = 0; depth < 12; ++depth) {
    const std::string head_path = dir + "/.git/HEAD";
    FILE *f = std::fopen(head_path.c_str(), "r");
    if (f) {
      char buf[256] = {};
      const bool ok = std::fgets(buf, sizeof(buf), f) != nullptr;
      std::fclose(f);
      if (!ok) return {};
      std::string line(buf);
      while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
      const std::string prefix = "ref: refs/heads/";
      if (line.rfind(prefix, 0) == 0) return line.substr(prefix.size());
      return {};
    }
    const size_t slash = dir.find_last_of('/');
    if (slash == std::string::npos || slash == 0) break;
    dir = dir.substr(0, slash);
  }
  return {};
}

GitStatusInfo get_git_status_async() {
  char cwd_buf[4096] = {};
  if (!::getcwd(cwd_buf, sizeof(cwd_buf))) return {};
  const std::string cwd(cwd_buf);
  const auto now = std::chrono::steady_clock::now();

  const std::string live_branch = read_git_head_branch_fast(cwd);
  GitStatusInfo snapshot;
  bool should_spawn = false;
  {
    std::lock_guard<std::mutex> lock(git_status_mutex);
    if (git_status_cache.cwd != cwd) {
      git_status_cache = {};
      git_status_cache.cwd = cwd;
      git_status_cache.branch = live_branch;
      should_spawn = true;
    } else {
      const bool branch_changed = git_status_cache.branch != live_branch;
      git_status_cache.branch = live_branch;
      if (!git_status_cache.updating &&
          (branch_changed || now - git_status_cache.updated > std::chrono::seconds(2))) {
        should_spawn = true;
      }
    }
    if (should_spawn) git_status_cache.updating = true;
    snapshot = git_status_cache;
  }

  if (should_spawn) {
    std::thread([cwd]() {
      std::string branch;
      bool dirty = false;
      int ahead = 0;
      int behind = 0;
      std::string cmd = "git -C '" + cwd + "' status --porcelain=v2 --branch 2>/dev/null";
      if (FILE *git = ::popen(cmd.c_str(), "r")) {
        char buffer[512];
        while (std::fgets(buffer, sizeof(buffer), git)) {
          std::string line(buffer);
          while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
          if (line.rfind("# branch.head ", 0) == 0) {
            const std::string h = line.substr(14);
            if (h != "(detached)") branch = h;
          } else if (line.rfind("# branch.ab ", 0) == 0) {
            std::sscanf(line.c_str() + 12, "+%d -%d", &ahead, &behind);
          } else if (!line.empty() && line[0] != '#') {
            dirty = true;
          }
        }
        ::pclose(git);
      }
      std::lock_guard<std::mutex> lock(git_status_mutex);
      if (git_status_cache.cwd == cwd) {
        git_status_cache.branch = branch;
        git_status_cache.dirty = dirty;
        git_status_cache.ahead = ahead;
        git_status_cache.behind = behind;
        git_status_cache.updated = std::chrono::steady_clock::now();
        git_status_cache.updating = false;
      }
    }).detach();
  }
  return snapshot;
}

std::string current_git_branch() {
  return get_git_status_async().branch;
}

std::string format_duration_ms(long long ms) {
  if (ms < 0) return {};
  if (ms < 1000) return std::to_string(ms) + "ms";
  std::ostringstream oss;
  oss.setf(std::ios::fixed);
  oss.precision(1);
  oss << (static_cast<double>(ms) / 1000.0) << "s";
  return oss.str();
}

int visible_ansi_width(const std::string &text) {
  int w = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\x01' || text[i] == '\x02') continue;
    if (text[i] == 0x1b && i + 1 < text.size() && text[i + 1] == '[') {
      size_t end = i + 2;
      while (end < text.size() && !(text[end] >= '@' && text[end] <= '~')) ++end;
      if (end < text.size()) { i = end; continue; }
    }
    ++w;
  }
  return w;
}

std::string build_rprompt() {
  const std::string format = janet_rprompt_format();
  if (format.empty()) return {};
  const GitStatusInfo git = janet_git_branch_enabled() ? get_git_status_async() : GitStatusInfo{};
  const int st = last_status();
  std::string status_str = st == 0 ? "" : (std::string(ansi::reset) + "\033[31m" + std::to_string(st) + ansi::reset);
  std::string duration_str = last_command_duration_ms >= 100 ? format_duration_ms(last_command_duration_ms) : "";
  std::string dirty_str = git.dirty ? "*" : "";
  if (git.ahead > 0) dirty_str += "+" + std::to_string(git.ahead);
  if (git.behind > 0) dirty_str += "-" + std::to_string(git.behind);
  char time_buf[16] = {};
  std::time_t now_t = std::time(nullptr);
  if (std::tm *lt = std::localtime(&now_t)) std::strftime(time_buf, sizeof(time_buf), "%H:%M", lt);

  auto replace_all = [](std::string &s, const std::string &from, const std::string &to) {
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
      s.replace(pos, from.size(), to);
      pos += to.size();
    }
  };
  std::string out = format;
  replace_all(out, "{status}", status_str);
  replace_all(out, "{duration}", duration_str);
  replace_all(out, "{branch}", git.branch);
  replace_all(out, "{dirty}", dirty_str);
  replace_all(out, "{time}", time_buf);
  return out;
}

std::string command_word_value(const std::string &word) {
  std::string value;
  for (size_t i = 0; i < word.size(); ++i) {
    if (word[i] == '\x01' || word[i] == '\x02') continue;
    if (word[i] == '\\' && i + 1 < word.size()) { value += word[++i]; continue; }
    value += word[i];
  }
  return value;
}

struct CommandColorSpan { size_t begin; size_t end; std::string color; };

std::vector<CommandColorSpan> command_color_spans(const std::string &line) {
  std::vector<CommandColorSpan> spans;
  std::vector<ShellToken> tokens;
  try { tokens = tokenize(line); } catch (...) { return spans; }
  bool command_expected = true;
  bool for_header = false;
  bool case_header = false;
  bool skip_redirection_target = false;
  for (const auto &token : tokens) {
    const std::string word = static_cast<const std::string &>(token);
    if (skip_redirection_target) { skip_redirection_target = false; continue; }
    if (word == "<" || word == ">" || word == ">>" || word == "2>" ||
        word == "2>>" || word == "&>" || word == "&>>" || word == "<<" || word == "<<-") {
      skip_redirection_target = true;
      continue;
    }
    if (for_header) {
      if (word == "do") { for_header = false; command_expected = true; }
      continue;
    }
    if (case_header) {
      if (word == "in") case_header = false;
      continue;
    }
    if (word == ";" || word == "&&" || word == "||" || word == "|" || word == "&" || word == "\n") {
      command_expected = true;
      continue;
    }
    if (!command_expected) continue;
    if (word == "for") { for_header = true; continue; }
    if (word == "case") { case_header = true; continue; }
    if (word == "if" || word == "then" || word == "else" || word == "elif" ||
        word == "while" || word == "until" || word == "do" || word == "!" ||
        word == "in" || word == "esac") continue;
    const std::string value = command_word_value(word);
    if (value.empty()) continue;
    size_t equal = value.find('=');
    if (equal != std::string::npos && equal > 0 &&
        (std::isalpha(static_cast<unsigned char>(value[0])) || value[0] == '_') &&
        std::all_of(value.begin() + 1, value.begin() + equal, [](unsigned char c) { return std::isalnum(c) || c == '_'; }))
      continue;
    if (value.find('$') != std::string::npos || value.find('`') != std::string::npos) {
      command_expected = false;
      continue;
    }
    const std::string color = shell_command_resolves(value) ? color_code("valid-command") : color_code("invalid-command");
    if (!color.empty()) spans.push_back({token.source_begin, token.source_end, color});
    command_expected = false;
  }
  return spans;
}

std::string marked_text(const std::string &text) {
  if (text.empty()) return {};
  return std::string(1, '\001') + text + std::string(1, '\002');
}

void append_cursor_command(std::string &output, char command, size_t count) {
  output += ansi::cursor_cmd(command, count);
}

void append_display_text(std::string &output, const std::string &text,
                         int &row, int &column, int width, bool prompt = false) {
  bool nonprinting = false;
  bool wrap_pending = false;
  std::mbstate_t state{};
  for (size_t i = 0; i < text.size();) {
    const unsigned char byte = static_cast<unsigned char>(text[i]);
    if (prompt && (byte == '\001' || byte == '\002')) {
      nonprinting = byte == '\001'; ++i; continue;
    }
    if (nonprinting) { output += text[i++]; continue; }
    if (byte == 0x1b && i + 1 < text.size() && text[i + 1] == '[') {
      size_t end = i + 2;
      while (end < text.size() && !(text[end] >= '@' && text[end] <= '~')) ++end;
      if (end < text.size()) { output.append(text, i, end - i + 1); i = end + 1; continue; }
    }
    if (byte == '\n') { output += "\r\n"; ++row; column = 0; wrap_pending = false; ++i; state = {}; continue; }
    if (byte < 0x20 || byte == 0x7f) {
      if (wrap_pending || column + 2 > width) { output += "\r\n"; ++row; column = 0; wrap_pending = false; }
      output += '^'; output += byte == 0x7f ? '?' : static_cast<char>(byte + '@');
      column += 2;
      if (column >= width) { column = width; wrap_pending = true; }
      ++i; state = {}; continue;
    }
    wchar_t character = 0;
    const size_t bytes = std::mbrtowc(&character, text.data() + i, text.size() - i, &state);
    size_t consumed = bytes;
    int cells = 1;
    if (bytes == static_cast<size_t>(-1) || bytes == static_cast<size_t>(-2)) {
      state = {}; consumed = 1;
    } else if (bytes == 0) { consumed = 1; cells = 0; }
    else cells = std::max(::wcwidth(character), 0);
    if (cells && (wrap_pending || column + cells > width)) { output += "\r\n"; ++row; column = 0; wrap_pending = false; }
    output.append(text, i, consumed); i += consumed; column += cells;
    if (column >= width) { column = width; wrap_pending = true; }
  }
}

void append_colored_line(std::string &output, const std::string &line,
                         int &row, int &column, int width,
                         size_t point, size_t &target_row,
                         size_t &target_column,
                         const std::string &continuation_prompt = {}) {
  const std::string full_line = renderer_command_prefix + line;
  const auto full_spans = command_color_spans(full_line);
  std::vector<CommandColorSpan> spans;
  for (const auto &span : full_spans) {
    if (span.begin < renderer_command_prefix.size()) continue;
    spans.push_back({span.begin - renderer_command_prefix.size(),
                     span.end - renderer_command_prefix.size(), span.color});
  }
  size_t span_index = 0;
  bool target_saved = false;
  bool wrap_pending = column >= width;
  for (size_t i = 0; i <= line.size();) {
    if (span_index < spans.size() && spans[span_index].begin == i && colors_enabled())
      output += spans[span_index].color;
    if (!target_saved && i == point) {
      if (wrap_pending) { target_row = static_cast<size_t>(row + 1); target_column = 0; }
      else { target_row = static_cast<size_t>(row); target_column = static_cast<size_t>(column); }
      target_saved = true;
    }
    if (i == line.size()) break;
    const unsigned char byte = static_cast<unsigned char>(line[i]);
    size_t consumed = 1;
    int cells = 1;
    if (line[i] == '\n') {
      output += "\r\n"; ++row; column = 0; wrap_pending = false; cells = 0;
      if (!continuation_prompt.empty()) {
        if (colors_enabled()) output += "\033[0m";
        append_display_text(output, continuation_prompt, row, column, width, true);
        if (column >= width) { output += "\r\n"; ++row; column = 0; }
      }
    } else if (byte < 0x20 || byte == 0x7f) {
      if (wrap_pending || column + 2 > width) { output += "\r\n"; ++row; column = 0; wrap_pending = false; }
      output += '^'; output += byte == 0x7f ? '?' : static_cast<char>(byte + '@'); column += 2; cells = 0;
      if (column >= width) { column = width; wrap_pending = true; }
    } else {
      wchar_t character = 0;
      std::mbstate_t state{};
      const size_t bytes = std::mbrtowc(&character, line.data() + i, line.size() - i, &state);
      if (bytes != static_cast<size_t>(-1) && bytes != static_cast<size_t>(-2) && bytes != 0) {
        consumed = bytes;
        cells = std::max(::wcwidth(character), 0);
      }
      if (cells && (wrap_pending || column + cells > width)) { output += "\r\n"; ++row; column = 0; wrap_pending = false; }
      output.append(line, i, consumed);
      column += cells;
      if (column >= width) { column = width; wrap_pending = true; }
    }
    const size_t next = i + consumed;
    if (span_index < spans.size() && spans[span_index].end == next) {
      if (colors_enabled()) output += "\033[0m";
      ++span_index;
    }
    i = next;
  }
}

void current_terminal_size(int &rows, int &cols) {
  winsize ws{};
  const int fd = rl_outstream ? ::fileno(rl_outstream) : STDOUT_FILENO;
  if (fd >= 0 && ::ioctl(fd, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) {
    rows = ws.ws_row > 0 ? ws.ws_row : 24;
    cols = ws.ws_col;
    rl_set_screen_size(rows, cols);
    return;
  }
  rl_get_screen_size(&rows, &cols);
  if (rows <= 0) rows = 24;
  if (cols <= 0) cols = 80;
}

void dax_redisplay() {
  if (!rl_line_buffer || !rl_prompt) return;
  std::string output;
  int rows = 0, width = 80;
  current_terminal_size(rows, width);
  renderer_width = width;
  int row = 0, column = 0;
  if (renderer_started) {
    if (renderer_cursor_row > renderer_input_row)
      append_cursor_command(output, 'A', renderer_cursor_row - renderer_input_row);
    output += '\r';
    append_cursor_command(output, 'C', renderer_input_column);
    output += "\033[J";
    row = static_cast<int>(renderer_input_row);
    column = static_cast<int>(renderer_input_column);
  } else {
    output += "\r\033[J";
    append_display_text(output, rl_prompt, row, column, width, true);
    if (column >= width) { output += "\r\n"; ++row; column = 0; }
    renderer_input_row = static_cast<size_t>(row);
    renderer_input_column = static_cast<size_t>(column);
    renderer_started = true;
  }
  const std::string line(rl_line_buffer, static_cast<size_t>(std::max(rl_end, 0)));
  renderer_last_line = line;
  size_t target_row = 0, target_column = 0;
  const size_t point = static_cast<size_t>(std::clamp(rl_point, 0, rl_end));
  append_colored_line(output, line, row, column, width, point, target_row, target_column,
                      build_continuation_prompt());
  const std::string suggestion = current_suggestion();
  renderer_has_suggestion = !suggestion.empty();
  if (!suggestion.empty()) {
    if (column >= width) { output += "\r\n"; ++row; column = 0; }
    const int suggestion_row = row;
    renderer_suggestion_column = column;
    output += color_code("suggestion");
    // Suggestions are part of the displayed line for layout purposes even
    // though Readline's point remains at the end of the typed prefix.
    append_display_text(output, suggestion, row, column, width);
    renderer_suggestion_rows = row - suggestion_row;
    renderer_suggestion_end_column = column;
    renderer_suggestion_width = width;
    if (colors_enabled()) output += "\033[0m";
  }
  output += "\033[J";
  if (static_cast<size_t>(row) == renderer_input_row) {
    const std::string rprompt = build_rprompt();
    if (!rprompt.empty()) {
      const int rp_cols = visible_ansi_width(rprompt);
      if (rp_cols > 0 && column + rp_cols + 2 < width) {
        const int rp_col = width - rp_cols + 1;
        output += "\0337\r\033[" + std::to_string(rp_col) + "G" + rprompt + ansi::reset + "\0338";
      }
    }
  }
  if (static_cast<size_t>(row) > target_row)
    append_cursor_command(output, 'A', static_cast<size_t>(row) - target_row);
  else if (target_row > static_cast<size_t>(row))
    output += "\r\n";
  output += '\r';
  append_cursor_command(output, 'C', target_column);
  renderer_cursor_row = target_row;
  renderer_cursor_column = target_column;
  std::fwrite(output.data(), 1, output.size(), rl_outstream);
  std::fflush(rl_outstream);
}

int accept_suggestion(int count, int key) {
  const std::string suggestion = current_suggestion();
  if (suggestion.empty()) return rl_forward_char(count, key);
  rl_insert_text(suggestion.c_str());
  return 0;
}

int end_or_accept_suggestion(int count, int key) {
  if (rl_point != rl_end) return rl_end_of_line(count, key);
  return accept_suggestion(count, key);
}

bool move_point_line_up() {
  if (!rl_line_buffer || rl_point <= 0) return false;
  const std::string buf(rl_line_buffer, static_cast<size_t>(std::max(rl_end, 0)));
  const size_t pt = static_cast<size_t>(std::clamp(rl_point, 0, rl_end));
  const size_t cur_start = buf.rfind('\n', pt == 0 ? 0 : pt - 1);
  if (pt == 0 || cur_start == std::string::npos) return false;
  const size_t col = pt - (cur_start + 1);
  const size_t prev_end = cur_start;
  const size_t prev_start = prev_end == 0 ? std::string::npos : buf.rfind('\n', prev_end - 1);
  const size_t line_begin = prev_start == std::string::npos ? 0 : prev_start + 1;
  const size_t prev_len = prev_end - line_begin;
  rl_point = static_cast<int>(line_begin + std::min(col, prev_len));
  dax_redisplay();
  return true;
}

bool move_point_line_down() {
  if (!rl_line_buffer || rl_end <= 0) return false;
  const std::string buf(rl_line_buffer, static_cast<size_t>(std::max(rl_end, 0)));
  const size_t pt = static_cast<size_t>(std::clamp(rl_point, 0, rl_end));
  const size_t next_nl = buf.find('\n', pt);
  if (next_nl == std::string::npos) return false;
  const size_t cur_start = pt == 0 ? std::string::npos : buf.rfind('\n', pt - 1);
  const size_t line_begin = cur_start == std::string::npos ? 0 : cur_start + 1;
  const size_t col = pt - line_begin;
  const size_t next_begin = next_nl + 1;
  const size_t next_end = buf.find('\n', next_begin);
  const size_t next_len = (next_end == std::string::npos ? buf.size() : next_end) - next_begin;
  rl_point = static_cast<int>(next_begin + std::min(col, next_len));
  dax_redisplay();
  return true;
}

std::string history_search_input;
int history_search_point = 0;
int search_history_forward(int count, int key);
int search_history_backward(int count, int key) {
  if (move_point_line_up()) return 0;
  if (rl_last_func != search_history_backward && rl_last_func != search_history_forward) {
    history_search_input = rl_line_buffer;
    history_search_point = rl_point;
  }
  if (rl_last_func == search_history_backward) rl_last_func = rl_history_search_backward;
  else if (rl_last_func == search_history_forward) rl_last_func = rl_history_search_forward;
  return rl_history_search_backward(count, key);
}

int search_history_forward(int count, int key) {
  if (move_point_line_down()) return 0;
  const std::string previous = rl_line_buffer;
  if (rl_last_func == search_history_backward) rl_last_func = rl_history_search_backward;
  else if (rl_last_func == search_history_forward) rl_last_func = rl_history_search_forward;
  else return rl_history_search_forward(count, key);
  const int result = rl_history_search_forward(count, key);
  if (previous == rl_line_buffer) {
    rl_replace_line(history_search_input.c_str(), 0);
    rl_point = std::min(history_search_point, rl_end);
    dax_redisplay();
    return 0;
  }
  return result;
}

int fuzzy_history_search(int, int) {
  int rows = 24, cols = 80;
  rl_get_screen_size(&rows, &cols);
  const std::string initial(rl_line_buffer ? rl_line_buffer : "",
                            static_cast<size_t>(std::max(rl_end, 0)));
  // Clear current display before opening the inline picker.
  std::string clear_seq;
  if (renderer_started) {
    if (renderer_cursor_row > renderer_input_row)
      append_cursor_command(clear_seq, 'A', renderer_cursor_row - renderer_input_row);
    clear_seq += "\r\033[J";
    std::fwrite(clear_seq.data(), 1, clear_seq.size(), rl_outstream ? rl_outstream : stderr);
    std::fflush(rl_outstream ? rl_outstream : stderr);
  }
  auto selected = run_fuzzy_history_search(History::get_all(), initial, rows, cols);
  if (selected) {
    rl_replace_line(selected->c_str(), 0);
    rl_point = rl_end;
  }
  reset_interactive_renderer();
  dax_redisplay();
  return 0;
}

bool dax_expand_abbr_at_point() {
  const auto &abbrs = janet_abbreviations();
  if (abbrs.empty() || !rl_line_buffer || rl_point <= 0) return false;
  const int end = rl_point;
  int start = end;
  while (start > 0 && rl_line_buffer[start - 1] != ' ' && rl_line_buffer[start - 1] != '\t' &&
         rl_line_buffer[start - 1] != '\n' && rl_line_buffer[start - 1] != ';' &&
         rl_line_buffer[start - 1] != '|') {
    --start;
  }
  if (start >= end) return false;
  // Only expand when in command position (start of line or right after |, ;, &&, ||, \n).
  int check = start - 1;
  while (check >= 0 && (rl_line_buffer[check] == ' ' || rl_line_buffer[check] == '\t')) --check;
  if (check >= 0) {
    const char prev = rl_line_buffer[check];
    if (prev != ';' && prev != '|' && prev != '&' && prev != '\n') return false;
  }
  const std::string token(rl_line_buffer + start, static_cast<size_t>(end - start));
  for (const auto &[name, expansion] : abbrs) {
    if (token == name) {
      rl_delete_text(start, end);
      rl_point = start;
      rl_insert_text(expansion.c_str());
      return true;
    }
  }
  return false;
}

int dax_space_or_expand_abbr(int count, int key) {
  dax_expand_abbr_at_point();
  return rl_insert(count, key);
}

int dax_accept_or_newline(int count, int key) {
  const std::string current(rl_line_buffer ? rl_line_buffer : "",
                            static_cast<size_t>(std::max(rl_end, 0)));
  const std::string full = renderer_command_prefix + current;
  if (rl_line_buffer && rl_end > 0 && shell_input_incomplete(full)) {
    rl_insert_text("\n");
    dax_redisplay();
    return 0;
  }
  dax_expand_abbr_at_point();
  return rl_newline(count, key);
}

void dax_display_completion_matches(char **matches, int num_matches, int max_length) {
  rl_variable_bind("mark-directories", "off");
  rl_display_match_list(matches, num_matches, max_length);
  renderer_started = false;
  renderer_has_suggestion = false;
}

int dax_tab_complete(int count, int key) {
  if (rl_last_func == dax_tab_complete && completion_items.size() > 1 && ::isatty(STDIN_FILENO)) {
    std::vector<CompletionMenuItem> menu_items;
    menu_items.reserve(completion_items.size());
    for (const auto &raw : completion_items)
      menu_items.push_back(parse_completion_menu_item(raw));
    int rows = 24, cols = 80;
    current_terminal_size(rows, cols);
    std::fwrite("\r\n", 1, 2, stderr);
    std::fflush(stderr);
    auto picked = run_completion_menu(menu_items, rows, cols);
    if (picked) {
      int start = rl_point;
      while (start > 0 && rl_line_buffer[start - 1] != ' ' && rl_line_buffer[start - 1] != '\t')
        --start;
      rl_delete_text(start, rl_point);
      rl_point = start;
      rl_insert_text(picked->c_str());
    }
    reset_interactive_renderer();
    dax_redisplay();
    return 0;
  }
  return rl_menu_complete(count, key);
}

int dax_clear_screen(int, int) {
  std::fputs("\033[H\033[2J", rl_outstream);
  std::fflush(rl_outstream);
  renderer_started = false;
  dax_redisplay();
  return 0;
}

void configure_readline() {
  std::setlocale(LC_CTYPE, "");
  // Initialize Readline first so /etc/inputrc and ~/.inputrc cannot override
  // Dax's completion settings (e.g. mark-directories off).
  rl_initialize();
  rl_variable_bind("enable-bracketed-paste", "on");
  rl_variable_bind("mark-directories", "off");
  rl_attempted_completion_function = dax_attempted_completion;
  rl_completion_display_matches_hook = dax_display_completion_matches;
  rl_redisplay_function = dax_redisplay;
  // Zsh-style Tab completion: first Tab shows the longest common prefix and
  // lists all ambiguous candidates; second Tab opens the interactive menu.
  rl_variable_bind("show-all-if-ambiguous", "on");
  rl_variable_bind("show-all-if-unmodified", "on");
  rl_variable_bind("menu-complete-display-prefix", "on");
  rl_bind_key('\t', dax_tab_complete);
  rl_bind_key(' ', dax_space_or_expand_abbr);
  rl_bind_key('\r', dax_accept_or_newline);
  rl_bind_key('\n', dax_accept_or_newline);
  rl_bind_key(CTRL('l'), dax_clear_screen);
  rl_bind_key(CTRL('r'), fuzzy_history_search);
  rl_bind_keyseq("\e[A", search_history_backward);
  rl_bind_keyseq("\eOA", search_history_backward);
  rl_bind_keyseq("\e[B", search_history_forward);
  rl_bind_keyseq("\eOB", search_history_forward);
  rl_bind_keyseq("\e[C", accept_suggestion);
  rl_bind_keyseq("\eOC", accept_suggestion);
  rl_bind_keyseq("\e[F", end_or_accept_suggestion);
  rl_bind_keyseq("\eOF", end_or_accept_suggestion);
  rl_bind_keyseq("\e[4~", end_or_accept_suggestion);

  for (const auto &[seq, action] : janet_keybindings()) {
    rl_command_func_t *fn = nullptr;
    if (action == "fuzzy-history") fn = fuzzy_history_search;
    else if (action == "accept-suggestion") fn = accept_suggestion;
    else if (action == "end-or-accept-suggestion") fn = end_or_accept_suggestion;
    else if (action == "menu-complete") fn = rl_menu_complete;
    else if (action == "accept-or-newline") fn = dax_accept_or_newline;
    else if (action == "history-backward") fn = search_history_backward;
    else if (action == "history-forward") fn = search_history_forward;
    if (fn) rl_bind_keyseq(seq.c_str(), fn);
  }
}
} // namespace

void configure_interactive_readline() {
  if (shell_option_enabled("vi")) rl_vi_editing_mode(1, 0);
  else if (shell_option_enabled("emacs")) rl_emacs_editing_mode(1, 0);
  configure_readline();
}
void reset_interactive_renderer() {
  renderer_started = false;
  renderer_has_suggestion = false;
  renderer_last_line.clear();
}

static std::string interrupted_signal_text() {
  const char *echo_control = rl_variable_value("echo-control-characters");
  if (echo_control && std::strcmp(echo_control, "off") == 0) return {};
  termios tio{};
  if (tcgetattr(STDIN_FILENO, &tio) != 0) return "^C";
#ifdef ECHOCTL
  if ((tio.c_lflag & ECHOCTL) == 0) return {};
#endif
  const unsigned char intr = static_cast<unsigned char>(tio.c_cc[VINTR]);
  if (intr == 0) return {};
#ifdef _POSIX_VDISABLE
  if (intr == static_cast<unsigned char>(_POSIX_VDISABLE)) return {};
#endif
  if (intr < 0x20) return std::string{'^', static_cast<char>(intr + '@')};
  if (intr == 0x7f) return "^?";
  return std::string(1, static_cast<char>(intr));
}

static void clear_interrupted_input_display(bool keep_line) {
  std::string output;
  const std::string signal_text = interrupted_signal_text();
  if (renderer_started) {
    size_t cursor_row = renderer_cursor_row;
    // Readline echoes ^C at the input cursor. Account for that echo wrapping
    // before moving back to the beginning of the active prompt.
    if (!signal_text.empty() &&
        renderer_cursor_column + signal_text.size() > static_cast<size_t>(renderer_width))
      ++cursor_row;
    if (cursor_row > renderer_input_row)
      append_cursor_command(output, 'A', cursor_row - renderer_input_row);
    output += '\r';
    append_cursor_command(output, 'C', renderer_input_column);
    output += "\033[J";

    int row = static_cast<int>(renderer_input_row);
    int column = static_cast<int>(renderer_input_column);
    const int width = std::max(renderer_width, 1);
    if (keep_line && !renderer_last_line.empty()) {
      size_t unused_row = 0, unused_column = 0;
      append_colored_line(output, renderer_last_line, row, column, width,
                          renderer_last_line.size(), unused_row, unused_column);
      if (colors_enabled()) output += "\033[0m";
    }
    if (!signal_text.empty()) {
      append_display_text(output, signal_text, row, column, width);
      if (column != 0) output += "\r\n";
    } else {
      output += "\r\n";
    }
  } else {
    output += "\r\r\n";
  }
  FILE *stream = rl_outstream ? rl_outstream : stdout;
  std::fwrite(output.data(), 1, output.size(), stream);
  std::fflush(stream);
  reset_interactive_renderer();
}

std::string build_interactive_prompt() {
  if (auto prompt = shell_expand_prompt_variable("PS1")) return *prompt;
  char cwd[1024];
  if (getcwd(cwd, sizeof(cwd)) == nullptr) {
    const std::string color = color_code("prompt");
    return marked_text(color) + "> " + (color.empty() ? "" : marked_text("\033[0m"));
  }
  const std::string path(cwd);
  std::string dir_name;
  if (path == "/") dir_name = "/";
  else {
    const size_t last_slash = path.find_last_of('/');
    dir_name = last_slash == std::string::npos ? path : path.substr(last_slash + 1);
  }
  if (!janet_prompt().empty()) return janet_prompt();
  const std::string prompt_color = color_code("prompt");
  const std::string branch_color = color_code("git-branch");
  const std::string reset = prompt_color.empty() && branch_color.empty() ? "" : marked_text("\033[0m");
  const std::string branch = janet_git_branch_enabled() ? current_git_branch() : std::string();
  const std::string format = janet_prompt_format();
  if (!format.empty()) {
    std::string out = format;
    const std::string status_str = std::to_string(last_status());
    const std::string symbol_str = geteuid() == 0 ? "#" : ">";
    auto replace_token = [&](const std::string &token, const std::string &value) {
      size_t pos = 0;
      while ((pos = out.find(token, pos)) != std::string::npos) {
        out.replace(pos, token.size(), value);
        pos += value.size();
      }
    };
    replace_token("{dir}", marked_text(prompt_color) + dir_name + reset);
    replace_token("{branch}", branch.empty() ? "" : marked_text(branch_color) + "[" + branch + "]" + reset);
    replace_token("{status}", last_status() == 0 ? "" : marked_text(color_code("invalid-command")) + status_str + reset);
    replace_token("{symbol}", symbol_str);
    return out;
  }
  std::string vi_prefix;
  if (shell_option_enabled("vi")) {
    const bool is_cmd = (rl_get_keymap() == vi_movement_keymap);
    vi_prefix = marked_text(is_cmd ? color_code("invalid-command") : prompt_color) +
                (is_cmd ? "[N]" : "[I]") +
                (prompt_color.empty() ? " " : marked_text(ansi::reset) + " ");
  }
  std::string prompt = vi_prefix + marked_text(prompt_color) + dir_name;
  if (!branch.empty())
    prompt += " " + marked_text(branch_color) + "[" + branch + "]";
  prompt += prompt_color.empty() ? " > " : marked_text("\033[0m") + " > ";
  return prompt;
}

std::string build_continuation_prompt() {
  if (auto prompt = shell_expand_prompt_variable("PS2")) return *prompt;
  if (!janet_continuation_prompt().empty()) return janet_continuation_prompt();
  const std::string color = color_code("prompt");
  return marked_text(color) + "... " + (color.empty() ? "" : marked_text("\033[0m"));
}

void print_job_notifications(bool redraw_line) {
  const auto notifications = take_completed_job_notifications();
  if (notifications.empty()) return;
  if (redraw_line) rl_crlf();
  for (const auto &notification : notifications)
    std::cout << notification << '\n';
  std::cout.flush();
  if (redraw_line) {
    reset_interactive_renderer();
    rl_on_new_line();
    dax_redisplay();
  }
}

static int readline_job_event() {
  refresh_shell_terminal_dimensions(STDERR_FILENO,
                                    shell_state().interactive_shell);
  print_job_notifications(true);
  if (prompt_timeout_active && std::chrono::steady_clock::now() >= prompt_deadline) {
    prompt_timeout_active = false;
    prompt_timeout_hit = true;
    rl_done = 1;
  }
  return 0;
}

static void set_prompt_timeout(bool enabled) {
  prompt_timeout_active = false;
  prompt_timeout_hit = false;
  if (!enabled) return;
  const auto &state = shell_state();
  const auto configured = state.vars.find("TMOUT");
  const char *environment = std::getenv("TMOUT");
  const std::string value = configured != state.vars.end()
      ? configured->second : environment ? environment : "";
  if (value.empty()) return;
  char *end = nullptr;
  errno = 0;
  const double seconds = std::strtod(value.c_str(), &end);
  if (errno || end == value.c_str() || !end || *end || !std::isfinite(seconds) ||
      seconds <= 0 || seconds > 2147483.0) return;
  prompt_deadline = std::chrono::steady_clock::now() +
                    std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                        std::chrono::duration<double>(seconds));
  prompt_timeout_active = true;
}

static void run_prompt_command() {
  auto &state = shell_state();
  if (state.unset_vars.count("PROMPT_COMMAND")) return;
  const auto array = state.arrays.find("PROMPT_COMMAND");
  if (array != state.arrays.end()) {
    for (size_t index = 0; index < array->second.size(); ++index) {
      if (!shell_array_index_is_set("PROMPT_COMMAND", index) ||
          array->second[index].empty())
        continue;
      execute_line(array->second[index]);
      if (shell_should_exit()) break;
    }
    return;
  }
  const auto variable = state.vars.find("PROMPT_COMMAND");
  const char *environment_value = std::getenv("PROMPT_COMMAND");
  const std::string command = variable != state.vars.end()
      ? variable->second : environment_value ? environment_value : std::string();
  if (!command.empty()) execute_line(command);
}

int run_interactive_shell() {
  std::string line;
  std::string command_buffer;
  unsigned long long consecutive_eof_count = 0;

  // Default auto-cd to on for interactive sessions (can be disabled with `shopt -u autocd`).
  shell_state().autocd = true;

  // Bash only loads the history list when command history is enabled.
  if (shell_option_enabled("history")) History::load_from_file();

  configure_interactive_readline();

  setup_signals();
  rl_event_hook = readline_job_event;

  while (true) {
    if (command_buffer.empty()) run_prompt_command();
    if (shell_should_exit()) break;
    const std::string prompt_str = build_interactive_prompt();

    // Use readline for input with arrow key support
    const std::string continuation_prompt = build_continuation_prompt();
    std::string input_prompt = command_buffer.empty() ? prompt_str : continuation_prompt;
    if (command_buffer.empty() && ::isatty(STDOUT_FILENO)) {
      input_prompt = marked_text(ansi::osc133_prompt_start) + input_prompt +
                     marked_text(ansi::osc133_command_start);
    }
    renderer_command_prefix = command_buffer.empty() ? "" : command_buffer + '\n';
    if (command_buffer.empty()) janet_run_prompt_hook();
    set_prompt_timeout(command_buffer.empty());
    configure_interactive_readline();
    begin_readline_input();
    reset_interactive_renderer();
    char *input = readline(input_prompt.c_str());
    const bool input_interrupted = finish_readline_input();
    prompt_timeout_active = false;

    if (prompt_timeout_hit) {
      prompt_timeout_hit = false;
      if (input) std::free(input);
      std::cout << "\r\n";
      std::cout.flush();
      break;
    }

    // Handle Ctrl+D (EOF)
    if (!input) {
      if (command_buffer.empty() && shell_option_enabled("ignoreeof")) {
        const auto &state = shell_state();
        const auto configured = state.vars.find("IGNOREEOF");
        const char *environment = configured == state.vars.end()
            ? std::getenv("IGNOREEOF") : nullptr;
        const bool has_limit = configured != state.vars.end() || environment != nullptr;
        unsigned long long limit = has_limit ? 10 : 0;
        if (has_limit) {
          const std::string value = configured != state.vars.end()
              ? configured->second : environment;
          if (!value.empty()) {
            char *end = nullptr;
            errno = 0;
            const long long parsed = std::strtoll(value.c_str(), &end, 10);
            if (!errno && end != value.c_str() && *end == '\0')
              limit = parsed > 0 ? static_cast<unsigned long long>(parsed) : 0;
          }
        }
        if (consecutive_eof_count < limit) {
          ++consecutive_eof_count;
          std::cout << '\n';
          std::cout.flush();
          std::cerr << "Use \"" << (shell_state().login_shell ? "logout" : "exit")
                    << "\" to leave the shell.\n";
          continue;
        }
      }
      std::cout << "\n";
      break;
    }

    line = input;
    free(input);
    consecutive_eof_count = 0;

    if (input_interrupted) {
      clear_interrupted_input_display(command_buffer.empty());
      command_buffer.clear();
    }

    // The custom Readline renderer leaves the cursor exactly at rl_point;
    // Readline's newline handler does not advance the terminal in this mode.
    if (!input_interrupted) {
      if (renderer_has_suggestion) {
        std::string erase = "\0337\r";
        append_cursor_command(erase, 'C', renderer_suggestion_column);
        for (int row = 0; row <= renderer_suggestion_rows; ++row) {
          const int start = row == 0 ? renderer_suggestion_column : 0;
          const int end = row == renderer_suggestion_rows ? renderer_suggestion_end_column : renderer_suggestion_width;
          if (row) { erase += "\033[1B\r"; }
          if (end > start) erase += "\033[" + std::to_string(end - start) + "X";
        }
        erase += "\0338";
        std::cout << erase;
      }
      std::cout << "\r\n";
      std::cout.flush();
    }

    if (!input_interrupted && shell_histexpand_enabled()) {
      char *expanded = nullptr;
      const int expansion_status = history_expand(line.data(), &expanded);
      if (expansion_status < 0) {
        std::cerr << (expanded ? expanded : "dax: history expansion failed") << '\n';
        std::free(expanded);
        continue;
      }
      if (expanded && expansion_status > 0) {
        line = expanded;
        std::cout << line << '\n';
        if (expansion_status == 2) {
          if (shell_option_enabled("history")) History::add(line);
          std::free(expanded);
          continue;
        }
      }
      std::free(expanded);
    }

    if (line.empty() && command_buffer.empty())
      continue;

    if (!command_buffer.empty()) command_buffer += '\n';
    command_buffer += line;
    if (shell_option_enabled("history") && !shell_state().cmdhist) History::add(line);
    if (shell_input_incomplete(command_buffer)) continue;
    if (shell_option_enabled("history") && shell_state().cmdhist)
      History::add(history_entry_for_command(command_buffer,
                                             shell_state().lithist));
    if (auto prompt = shell_expand_prompt_variable("PS0")) {
      for (char ch : *prompt)
        if (ch != '\x01' && ch != '\x02') std::cout << ch;
      std::cout.flush();
    }
    const bool emit_osc133 = ::isatty(STDOUT_FILENO);
    if (emit_osc133) { std::cout << ansi::osc133_output_start; std::cout.flush(); }
    janet_run_preexec_hook(command_buffer);
    const auto cmd_start = std::chrono::steady_clock::now();
    execute_line(command_buffer);
    const auto cmd_end = std::chrono::steady_clock::now();
    last_command_duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(cmd_end - cmd_start).count();
    if (shell_option_enabled("history"))
      record_history_metadata(command_buffer, last_status(), last_command_duration_ms);
    if (emit_osc133) { std::cout << ansi::osc133_command_end(last_status()); std::cout.flush(); }
    janet_run_postexec_hook(command_buffer, last_status(), last_command_duration_ms);
    print_job_notifications();
    command_buffer.clear();
    if (shell_should_exit())
      break;

    // std::cout << "Not a built-in command: " << tokens[0] << "\n";

    //  std::cout << "Tokens: [";
    //  for (size_t i = 0; i < tokens.size(); ++i) {
    //      std::cout << tokens[i];
    //      if (i < tokens.size() - 1) std::cout << ",";
    //  }
    //  std::cout << "]\n";
  }

  // Bash saves the history list on exit only while command history is enabled.
  run_exit_trap();
  if (shell_option_enabled("history"))
    History::save_to_file(shell_state().histappend);

  janet_runtime_stop();
  rl_event_hook = nullptr;

  return shell_should_exit() ? requested_exit_status() : last_status();
}
