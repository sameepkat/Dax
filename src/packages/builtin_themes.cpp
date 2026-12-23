#include "builtin_themes.hpp"

// Add new built-in themes by appending an entry below:
//   { name, description,
//     valid_command, invalid_command, suggestion, prompt, git_branch }
//
// Colors are standard ANSI SGR escape sequences (16-color or 256-color).
const std::vector<ThemeColors> &builtin_themes() {
  static const std::vector<ThemeColors> themes = {
      {"dax", "Default Dax color scheme",
       "\033[32m", "\033[31m", "\033[90m", "\033[1;32m", "\033[36m"},
      {"high-contrast", "High-contrast bright ANSI palette",
       "\033[1;92m", "\033[1;91m", "\033[1;37m", "\033[1;92m", "\033[1;96m"},
      {"no-color", "Monochrome / colors disabled",
       "", "", "", "", ""},
      {"nord", "Cool arctic blue-gray palette",
       "\033[38;5;150m", "\033[38;5;174m", "\033[38;5;60m", "\033[1;38;5;110m", "\033[38;5;109m"},
      {"dracula", "Vibrant dark purple & cyan palette",
       "\033[38;5;84m", "\033[38;5;203m", "\033[38;5;61m", "\033[1;38;5;141m", "\033[38;5;117m"},
      {"tokyo-night", "Crisp indigo & sky-blue night palette",
       "\033[38;5;114m", "\033[38;5;204m", "\033[38;5;240m", "\033[1;38;5;111m", "\033[38;5;147m"},
      {"gruvbox", "Warm retro earth-tone palette",
       "\033[38;5;142m", "\033[38;5;167m", "\033[38;5;243m", "\033[1;38;5;214m", "\033[38;5;108m"},
      {"catppuccin-mocha", "Soothing dark pastel palette",
       "\033[38;5;151m", "\033[38;5;211m", "\033[38;5;60m", "\033[1;38;5;183m", "\033[38;5;117m"},
      {"catppuccin-latte", "Soft light pastel palette",
       "\033[38;5;28m", "\033[38;5;161m", "\033[38;5;247m", "\033[1;38;5;91m", "\033[38;5;31m"},
      {"one-dark", "Atom One Dark inspired palette",
       "\033[38;5;114m", "\033[38;5;204m", "\033[38;5;242m", "\033[1;38;5;75m", "\033[38;5;176m"},
      {"solarized-dark", "Precision dark cyan & yellow palette",
       "\033[38;5;64m", "\033[38;5;160m", "\033[38;5;240m", "\033[1;38;5;37m", "\033[38;5;136m"},
      {"solarized-light", "Precision light blue & orange palette",
       "\033[38;5;64m", "\033[38;5;160m", "\033[38;5;246m", "\033[1;38;5;33m", "\033[38;5;166m"},
      {"rose-pine", "Muted pine, iris, and rose palette",
       "\033[38;5;109m", "\033[38;5;211m", "\033[38;5;242m", "\033[1;38;5;183m", "\033[38;5;223m"},
      {"kanagawa", "Japanese wave-inspired indigo & gold",
       "\033[38;5;107m", "\033[38;5;204m", "\033[38;5;241m", "\033[1;38;5;179m", "\033[38;5;110m"},
      {"everforest", "Comfortable mossy forest dark palette",
       "\033[38;5;149m", "\033[38;5;210m", "\033[38;5;242m", "\033[1;38;5;108m", "\033[38;5;179m"},
      {"monokai", "Classic high-energy editor palette",
       "\033[38;5;148m", "\033[38;5;197m", "\033[38;5;242m", "\033[1;38;5;208m", "\033[38;5;81m"},
      {"nightfox", "Deep navy with soft teal accents",
       "\033[38;5;108m", "\033[38;5;174m", "\033[38;5;240m", "\033[1;38;5;110m", "\033[38;5;140m"},
      {"ayu-dark", "Minimal dark with warm amber highlights",
       "\033[38;5;150m", "\033[38;5;203m", "\033[38;5;240m", "\033[1;38;5;215m", "\033[38;5;117m"},
      {"palenight", "Material purple-slate night palette",
       "\033[38;5;150m", "\033[38;5;210m", "\033[38;5;60m", "\033[1;38;5;141m", "\033[38;5;117m"},
  };
  return themes;
}
