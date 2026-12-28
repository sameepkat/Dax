#include "package_manager.hpp"

#include "janet_runtime.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

std::string trim(const std::string &s) {
  size_t begin = 0;
  while (begin < s.size() && std::isspace(static_cast<unsigned char>(s[begin]))) ++begin;
  size_t end = s.size();
  while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
  return s.substr(begin, end - begin);
}

std::string tap_dir_name(const std::string &spec) {
  std::string out;
  for (char ch : spec) {
    if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_' || ch == '.')
      out.push_back(ch);
    else if (ch == '/' || ch == ':')
      out.append("--");
  }
  if (out.empty()) out = "tap";
  return out;
}

std::string infer_repo_name(const std::string &spec) {
  std::string s = trim(spec);
  while (!s.empty() && s.back() == '/') s.pop_back();
  const size_t slash = s.find_last_of('/');
  if (slash != std::string::npos) s = s.substr(slash + 1);
  if (s.size() > 4 && s.compare(s.size() - 4, 4, ".git") == 0)
    s.erase(s.size() - 4);
  return s;
}

// Run an external command directly with fork/execvp (no shell interpolation).
int run_argv(const std::vector<std::string> &args, std::string *captured_output = nullptr) {
  int pipe_fd[2] = {-1, -1};
  if (captured_output && ::pipe(pipe_fd) != 0) return -1;

  const pid_t pid = ::fork();
  if (pid < 0) {
    if (pipe_fd[0] >= 0) { ::close(pipe_fd[0]); ::close(pipe_fd[1]); }
    return -1;
  }
  if (pid == 0) {
    if (captured_output) {
      ::dup2(pipe_fd[1], STDOUT_FILENO);
      ::dup2(pipe_fd[1], STDERR_FILENO);
      ::close(pipe_fd[0]);
      ::close(pipe_fd[1]);
    }
    std::vector<char *> argv;
    argv.reserve(args.size() + 1);
    for (const auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    ::execvp(argv[0], argv.data());
    ::_exit(127);
  }
  if (captured_output) {
    ::close(pipe_fd[1]);
    char buf[512];
    ssize_t n;
    while ((n = ::read(pipe_fd[0], buf, sizeof(buf))) > 0)
      captured_output->append(buf, static_cast<size_t>(n));
    ::close(pipe_fd[0]);
  }
  int status = 0;
  ::waitpid(pid, &status, 0);
  if (WIFEXITED(status)) return WEXITSTATUS(status);
  return -1;
}

std::string read_git_origin(const fs::path &repo_dir) {
  std::string out;
  if (run_argv({"git", "-C", repo_dir.string(), "remote", "get-url", "origin"}, &out) == 0)
    return trim(out);
  return {};
}

std::string janet_escape_string(const std::string &s) {
  std::string out;
  out.reserve(s.size() + 2);
  out.push_back('"');
  for (char ch : s) {
    if (ch == '\\' || ch == '"') { out.push_back('\\'); out.push_back(ch); }
    else if (ch == '\n') out.append("\\n");
    else out.push_back(ch);
  }
  out.push_back('"');
  return out;
}

void remove_completion_links_for(const std::string &pkg_dir_str) {
  const fs::path comp_dir = fs::path(dax_config_dir()) / "completions";
  std::error_code ec;
  if (!fs::is_directory(comp_dir, ec)) return;
  for (const auto &entry : fs::directory_iterator(comp_dir, ec)) {
    if (!entry.is_symlink(ec)) continue;
    const fs::path target = fs::read_symlink(entry.path(), ec);
    if (!ec && target.string().find(pkg_dir_str) == 0)
      fs::remove(entry.path(), ec);
  }
}

void link_completion_files(const InstalledPackage &pkg) {
  if (pkg.type != "completion") return;
  const fs::path pkg_path(pkg.path);
  const fs::path comp_dir = fs::path(dax_config_dir()) / "completions";
  std::error_code ec;
  fs::create_directories(comp_dir, ec);

  const fs::path sub_dir = pkg_path / "completions";
  if (fs::is_directory(sub_dir, ec)) {
    for (const auto &entry : fs::directory_iterator(sub_dir, ec)) {
      if (entry.is_regular_file(ec) && entry.path().extension() == ".janet") {
        const fs::path link_path = comp_dir / entry.path().filename();
        fs::remove(link_path, ec);
        fs::create_symlink(entry.path(), link_path, ec);
      }
    }
    return;
  }
  const fs::path entry_file = pkg_path / pkg.entry;
  if (fs::is_regular_file(entry_file, ec)) {
    const fs::path link_path = comp_dir / (pkg.name + ".janet");
    fs::remove(link_path, ec);
    fs::create_symlink(entry_file, link_path, ec);
  }
}

} // namespace

std::string dax_config_dir() {
  if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
    return std::string(xdg) + "/dax";
  if (const char *home = std::getenv("HOME"); home && *home)
    return std::string(home) + "/.config/dax";
  return ".config/dax";
}

std::string dax_data_dir() {
  if (const char *xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg)
    return std::string(xdg) + "/dax";
  if (const char *home = std::getenv("HOME"); home && *home)
    return std::string(home) + "/.local/share/dax";
  return ".local/share/dax";
}

std::string dax_state_path() { return dax_config_dir() + "/state.janet"; }
std::string dax_packages_dir() { return dax_data_dir() + "/packages"; }
std::string dax_taps_dir() { return dax_data_dir() + "/taps"; }
std::string default_tap_repo() {
  if (const char *env = std::getenv("DAX_DEFAULT_TAP"); env && *env)
    return env;
  return "sameepkat/dax-registry";
}

bool is_safe_package_name(const std::string &name) {
  if (name.empty() || name == "." || name == "..") return false;
  for (unsigned char ch : name) {
    if (!(std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.'))
      return false;
  }
  return true;
}

bool command_exists_in_path(const std::string &cmd) {
  if (cmd.empty()) return false;
  if (cmd.find('/') != std::string::npos)
    return ::access(cmd.c_str(), X_OK) == 0;
  const char *path_env = std::getenv("PATH");
  if (!path_env || !*path_env) return false;
  std::stringstream ss(path_env);
  std::string dir;
  while (std::getline(ss, dir, ':')) {
    if (dir.empty()) dir = ".";
    const fs::path candidate = fs::path(dir) / cmd;
    if (::access(candidate.c_str(), X_OK) == 0)
      return true;
  }
  return false;
}

std::string normalize_repo_url(const std::string &spec) {
  const std::string s = trim(spec);
  if (s.empty()) return {};
  if (s.find("://") != std::string::npos || s.rfind("git@", 0) == 0 ||
      s.front() == '/' || s.rfind("./", 0) == 0 || s.rfind("../", 0) == 0) {
    return s;
  }
  // Treat owner/repo shorthand as GitHub HTTPS.
  if (s.find('/') != std::string::npos && s.find(' ') == std::string::npos) {
    return "https://github.com/" + s +
           (s.size() > 4 && s.compare(s.size() - 4, 4, ".git") == 0 ? "" : ".git");
  }
  return s;
}

DaxPackageState load_package_state() {
  DaxPackageState state;
  state.taps.push_back(default_tap_repo());
  std::ifstream file(dax_state_path());
  if (!file) return state;

  // Read our structured state.janet directly so we don't depend on Janet being initialized.
  std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  auto extract_strings = [](const std::string &section) {
    std::vector<std::string> items;
    size_t i = 0;
    while (i < section.size()) {
      if (section[i] != '"') { ++i; continue; }
      ++i;
      std::string val;
      while (i < section.size() && section[i] != '"') {
        if (section[i] == '\\' && i + 1 < section.size()) {
          ++i;
          if (section[i] == 'n') val.push_back('\n');
          else val.push_back(section[i]);
        } else {
          val.push_back(section[i]);
        }
        ++i;
      }
      if (i < section.size()) ++i;
      items.push_back(std::move(val));
    }
    return items;
  };
  auto extract_line_value = [&](const std::string &key) -> std::string {
    const size_t pos = content.find(key);
    if (pos == std::string::npos) return {};
    const size_t line_end = content.find('\n', pos);
    return content.substr(pos + key.size(),
                          line_end == std::string::npos ? std::string::npos : line_end - (pos + key.size()));
  };
  const std::string theme_line = extract_line_value(":theme ");
  if (!theme_line.empty()) {
    auto vals = extract_strings(theme_line);
    if (!vals.empty() && !vals.front().empty())
      state.active_theme = vals.front();
  }
  const std::string enabled_line = extract_line_value(":enabled-addons ");
  if (!enabled_line.empty())
    state.enabled_addons = extract_strings(enabled_line);
  const std::string taps_line = extract_line_value(":taps ");
  if (!taps_line.empty())
    state.taps = extract_strings(taps_line);
  return state;
}

bool save_package_state(const DaxPackageState &state) {
  std::error_code ec;
  fs::create_directories(dax_config_dir(), ec);
  if (ec) return false;
  std::ofstream out(dax_state_path(), std::ios::trunc);
  if (!out) return false;
  out << "# Managed by `dax theme`, `dax addons`, and `dax market`.\n";
  out << "{:theme " << janet_escape_string(state.active_theme) << "\n";
  out << " :enabled-addons [";
  for (size_t i = 0; i < state.enabled_addons.size(); ++i) {
    if (i) out << ' ';
    out << janet_escape_string(state.enabled_addons[i]);
  }
  out << "]\n";
  out << " :taps [";
  for (size_t i = 0; i < state.taps.size(); ++i) {
    if (i) out << ' ';
    out << janet_escape_string(state.taps[i]);
  }
  out << "]}\n";
  return static_cast<bool>(out);
}

std::vector<InstalledPackage> list_installed_packages() {
  std::vector<InstalledPackage> result;
  const fs::path root(dax_packages_dir());
  std::error_code ec;
  if (!fs::is_directory(root, ec)) return result;
  const DaxPackageState state = load_package_state();
  const std::unordered_set<std::string> enabled_set(
      state.enabled_addons.begin(), state.enabled_addons.end());

  for (const auto &entry : fs::directory_iterator(root, ec)) {
    if (!entry.is_directory(ec)) continue;
    InstalledPackage pkg;
    pkg.path = entry.path().string();
    pkg.name = entry.path().filename().string();
    pkg.type = "addon";
    pkg.entry = "init.janet";
    const fs::path manifest_path = entry.path() / "dax-pkg.janet";
    if (fs::is_regular_file(manifest_path, ec)) {
      if (auto manifest = janet_parse_package_manifest(manifest_path.string())) {
        pkg.version = manifest->version;
        pkg.author = manifest->author;
        pkg.description = manifest->description;
        pkg.type = manifest->type;
        pkg.entry = manifest->entry;
        pkg.requires_bins = manifest->requires_bins;
      }
    } else if (fs::is_regular_file(entry.path() / "theme.janet", ec)) {
      pkg.type = "theme";
      pkg.entry = "theme.janet";
    }
    pkg.repo_url = read_git_origin(entry.path());
    pkg.enabled = (pkg.type == "theme")
                      ? (state.active_theme == pkg.name)
                      : (enabled_set.count(pkg.name) != 0);
    result.push_back(std::move(pkg));
  }
  std::sort(result.begin(), result.end(),
            [](const InstalledPackage &a, const InstalledPackage &b) {
              return a.name < b.name;
            });
  return result;
}

PackageResult install_package(const std::string &spec,
                              const std::string &ref,
                              bool enable_after_install) {
  std::string repo_spec = spec;
  std::string subdir;
  if (const size_t hash = spec.find('#'); hash != std::string::npos) {
    repo_spec = spec.substr(0, hash);
    subdir = spec.substr(hash + 1);
    while (!subdir.empty() && subdir.front() == '/') subdir.erase(subdir.begin());
    while (!subdir.empty() && subdir.back() == '/') subdir.pop_back();
    if (subdir.empty()) return {false, "Empty subpath after '#' in repository specification"};
    const fs::path sub_path(subdir);
    if (sub_path.is_absolute()) return {false, "Subpath must be relative: " + subdir};
    for (const auto &part : sub_path) {
      if (part == "..") return {false, "Subpath must not contain '..': " + subdir};
    }
  }

  const std::string url = normalize_repo_url(repo_spec);
  if (url.empty()) return {false, "Empty repository specification"};
  std::error_code ec;
  fs::create_directories(dax_packages_dir(), ec);
  if (ec) return {false, "Could not create packages directory: " + ec.message()};

  // Clone into a temporary directory first so we can read dax-pkg.janet safely.
  const fs::path tmp_dir = fs::path(dax_packages_dir()) / (".tmp-" + std::to_string(::getpid()));
  fs::remove_all(tmp_dir, ec);
  std::vector<std::string> cmd = {"git", "clone", "--depth", "1"};
  if (!ref.empty()) {
    cmd.push_back("--branch");
    cmd.push_back(ref);
  }
  cmd.push_back(url);
  cmd.push_back(tmp_dir.string());

  std::string output;
  if (run_argv(cmd, &output) != 0) {
    fs::remove_all(tmp_dir, ec);
    return {false, "git clone failed: " + trim(output)};
  }

  const fs::path src_dir = subdir.empty() ? tmp_dir : (tmp_dir / subdir);
  if (!fs::is_directory(src_dir, ec)) {
    fs::remove_all(tmp_dir, ec);
    return {false, "Subpath not found in repository: " + subdir};
  }

  std::string pkg_name = subdir.empty() ? infer_repo_name(repo_spec) : fs::path(subdir).filename().string();
  std::string pkg_type = "addon";
  std::string pkg_entry = "init.janet";
  std::vector<std::string> pkg_requires;
  const fs::path manifest_path = src_dir / "dax-pkg.janet";
  if (fs::is_regular_file(manifest_path, ec)) {
    if (auto manifest = janet_parse_package_manifest(manifest_path.string())) {
      if (is_safe_package_name(manifest->name)) pkg_name = manifest->name;
      pkg_type = manifest->type;
      pkg_entry = manifest->entry;
      pkg_requires = manifest->requires_bins;
    }
  } else if (fs::is_regular_file(src_dir / "theme.janet", ec)) {
    pkg_type = "theme";
    pkg_entry = "theme.janet";
  }

  if (!is_safe_package_name(pkg_name)) {
    fs::remove_all(tmp_dir, ec);
    return {false, "Invalid package name derived from repository: " + pkg_name};
  }

  const fs::path dest = fs::path(dax_packages_dir()) / pkg_name;
  if (fs::exists(dest, ec)) {
    fs::remove_all(tmp_dir, ec);
    return {false, "Package '" + pkg_name + "' is already installed (use `dax update " + pkg_name + "`)"};
  }
  fs::rename(src_dir, dest, ec);
  if (ec) {
    fs::remove_all(tmp_dir, ec);
    return {false, "Failed to move package into place: " + ec.message()};
  }
  if (!subdir.empty()) {
    fs::remove_all(tmp_dir, ec);
  }
  {
    std::ofstream src_meta(dest / ".dax-source");
    if (src_meta) src_meta << spec << "\n" << ref << "\n";
  }

  if (enable_after_install) {
    if (pkg_type == "theme") {
      load_dax_packages_into_runtime();
      set_active_theme(pkg_name);
    } else {
      set_package_enabled(pkg_name, true);
    }
  }
  (void)pkg_entry;
  std::string msg = "Installed " + pkg_type + " '" + pkg_name + "'";
  std::string missing;
  for (const auto &bin : pkg_requires) {
    if (!command_exists_in_path(bin)) {
      if (!missing.empty()) missing += ", ";
      missing += bin;
    }
  }
  if (!missing.empty()) {
    msg += " (missing required command(s): " + missing +
           " — install via your system package manager)";
  }
  return {true, msg};
}

PackageResult remove_package(const std::string &name) {
  if (!is_safe_package_name(name)) return {false, "Invalid package name: " + name};
  const fs::path dest = fs::path(dax_packages_dir()) / name;
  std::error_code ec;
  if (!fs::is_directory(dest, ec))
    return {false, "Package '" + name + "' is not installed"};
  remove_completion_links_for(dest.string());
  fs::remove_all(dest, ec);
  if (ec) return {false, "Failed to remove package: " + ec.message()};

  DaxPackageState state = load_package_state();
  state.enabled_addons.erase(
      std::remove(state.enabled_addons.begin(), state.enabled_addons.end(), name),
      state.enabled_addons.end());
  if (state.active_theme == name) state.active_theme = "dax";
  save_package_state(state);
  return {true, "Removed '" + name + "'"};
}

PackageResult update_package(const std::string &name) {
  if (!is_safe_package_name(name)) return {false, "Invalid package name: " + name};
  const fs::path dest = fs::path(dax_packages_dir()) / name;
  std::error_code ec;
  if (!fs::is_directory(dest, ec))
    return {false, "Package '" + name + "' is not installed"};
  if (fs::is_directory(dest / ".git", ec)) {
    std::string output;
    if (run_argv({"git", "-C", dest.string(), "pull", "--ff-only"}, &output) != 0)
      return {false, "Failed to update '" + name + "': " + trim(output)};
    return {true, "Updated '" + name + "': " + trim(output)};
  }
  std::ifstream src_meta(dest / ".dax-source");
  std::string spec, ref;
  if (!src_meta || !std::getline(src_meta, spec) || trim(spec).empty()) {
    return {false, "Cannot update '" + name + "': missing .git and .dax-source (try `dax remove " + name + "` and reinstall)"};
  }
  std::getline(src_meta, ref);
  spec = trim(spec);
  ref = trim(ref);
  src_meta.close();

  const fs::path backup = fs::path(dax_packages_dir()) / (".bak-" + name + "-" + std::to_string(::getpid()));
  fs::remove_all(backup, ec);
  fs::rename(dest, backup, ec);
  if (ec) return {false, "Failed to back up '" + name + "': " + ec.message()};

  PackageResult res = install_package(spec, ref, false);
  if (!res.ok) {
    fs::remove_all(dest, ec);
    fs::rename(backup, dest, ec);
    return {false, "Failed to update '" + name + "': " + res.message};
  }
  fs::remove_all(backup, ec);
  return {true, "Updated '" + name + "' from " + spec};
}

PackageResult update_all_packages() {
  const auto packages = list_installed_packages();
  if (packages.empty()) return {true, "No packages installed"};
  size_t updated = 0, failed = 0;
  for (const auto &pkg : packages) {
    if (update_package(pkg.name).ok) ++updated;
    else ++failed;
  }
  return {failed == 0,
          "Updated " + std::to_string(updated) + " package(s)" +
              (failed ? ", " + std::to_string(failed) + " failed" : "")};
}

PackageResult set_package_enabled(const std::string &name, bool enabled) {
  if (!is_safe_package_name(name)) return {false, "Invalid package name: " + name};
  const auto packages = list_installed_packages();
  const InstalledPackage *found = nullptr;
  for (const auto &pkg : packages) {
    if (pkg.name == name) { found = &pkg; break; }
  }
  if (!found) return {false, "Package '" + name + "' is not installed"};
  if (found->type == "theme") {
    return set_active_theme(enabled ? name : "dax");
  }

  DaxPackageState state = load_package_state();
  state.enabled_addons.erase(
      std::remove(state.enabled_addons.begin(), state.enabled_addons.end(), name),
      state.enabled_addons.end());
  if (enabled) {
    state.enabled_addons.push_back(name);
    link_completion_files(*found);
  } else {
    remove_completion_links_for(found->path);
  }
  if (!save_package_state(state))
    return {false, "Failed to write " + dax_state_path()};
  return {true, (enabled ? "Enabled '" : "Disabled '") + name + "'"};
}

PackageResult set_active_theme(const std::string &theme_name) {
  if (theme_name.empty()) return {false, "Theme name cannot be empty"};
  DaxPackageState state = load_package_state();
  state.active_theme = theme_name;
  if (!save_package_state(state))
    return {false, "Failed to write " + dax_state_path()};
  janet_set_colorscheme(theme_name);
  return {true, "Active theme set to '" + theme_name + "'"};
}

PackageResult tap_add(const std::string &spec) {
  const std::string s = trim(spec);
  const std::string url = normalize_repo_url(s);
  if (url.empty()) return {false, "Empty tap repository"};
  std::error_code ec;
  fs::create_directories(dax_taps_dir(), ec);
  const fs::path dest = fs::path(dax_taps_dir()) / tap_dir_name(s);
  if (!fs::is_directory(dest, ec)) {
    std::string output;
    if (run_argv({"git", "clone", "--depth", "1", url, dest.string()}, &output) != 0)
      return {false, "Failed to clone tap '" + s + "': " + trim(output)};
  }
  DaxPackageState state = load_package_state();
  if (std::find(state.taps.begin(), state.taps.end(), s) == state.taps.end())
    state.taps.push_back(s);
  save_package_state(state);
  return {true, "Added tap '" + s + "'"};
}

PackageResult tap_remove(const std::string &spec_or_dir) {
  DaxPackageState state = load_package_state();
  const auto old_size = state.taps.size();
  state.taps.erase(
      std::remove_if(state.taps.begin(), state.taps.end(),
                     [&](const std::string &t) {
                       return t == spec_or_dir || tap_dir_name(t) == spec_or_dir;
                     }),
      state.taps.end());
  std::error_code ec;
  fs::remove_all(fs::path(dax_taps_dir()) / tap_dir_name(spec_or_dir), ec);
  fs::remove_all(fs::path(dax_taps_dir()) / spec_or_dir, ec);
  if (state.taps.size() == old_size)
    return {false, "Tap '" + spec_or_dir + "' not found"};
  save_package_state(state);
  return {true, "Removed tap '" + spec_or_dir + "'"};
}

PackageResult tap_refresh_all() {
  const DaxPackageState state = load_package_state();
  std::error_code ec;
  fs::create_directories(dax_taps_dir(), ec);
  size_t ok = 0, failed = 0;
  for (const auto &tap : state.taps) {
    const fs::path dest = fs::path(dax_taps_dir()) / tap_dir_name(tap);
    std::string output;
    if (fs::is_directory(dest, ec)) {
      if (run_argv({"git", "-C", dest.string(), "pull", "--ff-only"}, &output) == 0) ++ok;
      else ++failed;
    } else {
      const std::string url = normalize_repo_url(tap);
      if (run_argv({"git", "clone", "--depth", "1", url, dest.string()}, &output) == 0) ++ok;
      else ++failed;
    }
  }
  return {failed == 0,
          "Refreshed " + std::to_string(ok) + " tap(s)" +
              (failed ? ", " + std::to_string(failed) + " unreachable/failed" : "")};
}

std::vector<MarketplaceItem> load_marketplace_items() {
  const DaxPackageState state = load_package_state();
  const auto installed = list_installed_packages();
  std::unordered_set<std::string> installed_names;
  for (const auto &pkg : installed) installed_names.insert(pkg.name);

  std::vector<MarketplaceItem> items;
  std::error_code ec;
  for (const auto &tap : state.taps) {
    const fs::path reg_path = fs::path(dax_taps_dir()) / tap_dir_name(tap) / "registry.janet";
    if (!fs::is_regular_file(reg_path, ec)) continue;
    for (const auto &entry : janet_parse_registry_file(reg_path.string())) {
      MarketplaceItem item;
      item.name = entry.name;
      item.repo = entry.repo;
      item.type = entry.type;
      item.author = entry.author;
      item.description = entry.description;
      item.tags = entry.tags;
      item.requires_bins = entry.requires_bins;
      item.tap_name = tap;
      item.installed = installed_names.count(entry.name) != 0;
      items.push_back(std::move(item));
    }
  }
  return items;
}

void load_dax_packages_into_runtime() {
  const DaxPackageState state = load_package_state();
  const auto installed = list_installed_packages();
  const std::unordered_set<std::string> enabled_set(
      state.enabled_addons.begin(), state.enabled_addons.end());

  std::error_code ec;
  for (const auto &pkg : installed) {
    if (pkg.type == "theme") {
      // Load theme palette definitions so `dax theme` can preview all installed themes.
      const fs::path entry_file = fs::path(pkg.path) / pkg.entry;
      if (fs::is_regular_file(entry_file, ec))
        janet_run_file(entry_file.string(), {});
    } else if (pkg.type == "addon" && enabled_set.count(pkg.name)) {
      const fs::path entry_file = fs::path(pkg.path) / pkg.entry;
      if (fs::is_regular_file(entry_file, ec))
        janet_run_file(entry_file.string(), {});
    }
  }
  if (!state.active_theme.empty())
    janet_set_colorscheme(state.active_theme);
}
