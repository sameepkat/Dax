#ifndef DAX_SUPPORT_ANSI_HPP
#define DAX_SUPPORT_ANSI_HPP

#include <string>

namespace ansi {

inline constexpr const char *reset = "\033[0m";
inline constexpr const char *bold = "\033[1m";
inline constexpr const char *reverse = "\033[7m";
inline constexpr const char *dim = "\033[90m";
inline constexpr const char *green = "\033[32m";
inline constexpr const char *cyan = "\033[36m";
inline constexpr const char *bold_cyan = "\033[1;36m";
inline constexpr const char *bold_yellow = "\033[1;33m";
inline constexpr const char *bold_red = "\033[1;31m";

inline constexpr const char *clear_screen = "\033[H\033[2J";
inline constexpr const char *clear_eos = "\033[J";
inline constexpr const char *clear_line = "\033[2K";

inline constexpr const char *alt_screen_on = "\033[?1049h\033[?25l";
inline constexpr const char *alt_screen_off = "\033[0m\033[?25h\033[?1049l";

// OSC 133 shell integration (FTCS) marks for modern terminals (foot, kitty, wezterm, ghostty).
inline constexpr const char *osc133_prompt_start = "\033]133;A\007";
inline constexpr const char *osc133_command_start = "\033]133;B\007";
inline constexpr const char *osc133_output_start = "\033]133;C\007";

inline std::string osc133_command_end(int status) {
  return "\033]133;D;" + std::to_string(status) + "\007";
}

inline std::string move_to(int row, int col) {
  return "\033[" + std::to_string(row) + ";" + std::to_string(col) + "H";
}

inline std::string cursor_cmd(char cmd, size_t count) {
  return count ? ("\033[" + std::to_string(count) + cmd) : std::string{};
}

} // namespace ansi

#endif // DAX_SUPPORT_ANSI_HPP
