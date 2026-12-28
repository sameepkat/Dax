#ifndef JANET_RUNTIME_HPP
#define JANET_RUNTIME_HPP

#include <optional>
#include <string>
#include <vector>

struct ThemeColors {
  std::string name;
  std::string description;
  std::string valid_command;
  std::string invalid_command;
  std::string suggestion;
  std::string prompt;
  std::string git_branch;
  std::string flag;
  std::string string_lit;
  std::string op;
  std::string comment;
  std::string path;
};

struct DaxPackageManifest {
  std::string name;
  std::string type; // "theme", "addon", or "completion"
  std::string version;
  std::string author;
  std::string description;
  std::string entry;
  std::string license;
  std::vector<std::string> requires_bins;
};

struct DaxRegistryEntry {
  std::string name;
  std::string repo;
  std::string type; // "theme", "addon", or "completion"
  std::string author;
  std::string description;
  std::vector<std::string> tags;
  std::vector<std::string> requires_bins;
};

bool janet_runtime_start();
int janet_run_file(const std::string &path, const std::vector<std::string> &args);
int janet_source_file(const std::string &path, const std::vector<std::string> &args);
int janet_run_restricted_file(const std::string &path, const std::string &workspace,
                             const std::vector<std::string> &args);
int janet_run_string(const std::string &source, const std::string &name = "<string>");
void janet_runtime_stop();
int janet_run_startup_hook();
int janet_run_chdir_hook();
int janet_run_preexec_hook(const std::string &cmd);
int janet_run_postexec_hook(const std::string &cmd, int status, long long duration_ms);
int janet_run_prompt_hook();
const std::string &janet_prompt();
const std::string &janet_prompt_format();
const std::string &janet_rprompt_format();
const std::string &janet_continuation_prompt();
const std::vector<std::pair<std::string, std::string>> &janet_keybindings();
const std::vector<std::pair<std::string, std::string>> &janet_abbreviations();
const std::string &janet_colorscheme();
bool janet_set_colorscheme(const std::string &name);
std::vector<ThemeColors> janet_available_themes();
ThemeColors janet_theme_colors(const std::string &name);
bool janet_git_branch_enabled();
std::optional<std::vector<std::string>> janet_complete(
    const std::string &command,
    const std::string &prefix,
    const std::vector<std::string> &words,
    size_t cword);
std::optional<DaxPackageManifest> janet_parse_package_manifest(const std::string &path);
std::vector<DaxRegistryEntry> janet_parse_registry_file(const std::string &path);

#endif
