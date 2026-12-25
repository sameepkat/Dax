#include "completions.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace {

bool starts_with(const std::string &value, const std::string &prefix) {
  return value.size() >= prefix.size() &&
         value.compare(0, prefix.size(), prefix) == 0;
}

std::vector<std::string> filter_prefix(const std::vector<std::string> &items,
                                       const std::string &prefix) {
  std::vector<std::string> matches;
  std::set<std::string> seen;
  for (const auto &item : items) {
    if (starts_with(item, prefix) && seen.insert(item).second)
      matches.push_back(item);
  }
  return matches;
}

std::vector<std::string> git_refs(const std::string &prefix) {
  std::vector<std::string> refs;
  FILE *pipe = ::popen("git for-each-ref --format='%(refname:short)' refs/heads refs/tags 2>/dev/null", "r");
  if (!pipe) return refs;
  char buffer[512];
  while (std::fgets(buffer, sizeof(buffer), pipe)) {
    std::string ref(buffer);
    while (!ref.empty() && (ref.back() == '\n' || ref.back() == '\r'))
      ref.pop_back();
    if (!ref.empty() && starts_with(ref, prefix))
      refs.push_back(std::move(ref));
  }
  ::pclose(pipe);
  std::sort(refs.begin(), refs.end());
  refs.erase(std::unique(refs.begin(), refs.end()), refs.end());
  return refs;
}

std::vector<std::string> complete_directories(const std::string &prefix) {
  std::string dir_part;
  std::string name_part = prefix;
  const size_t slash = prefix.find_last_of('/');
  if (slash != std::string::npos) {
    dir_part = prefix.substr(0, slash + 1);
    name_part = prefix.substr(slash + 1);
  }
  std::string search_dir = dir_part.empty() ? "." : dir_part;
  if (starts_with(search_dir, "~/")) {
    if (const char *home = std::getenv("HOME"); home && *home)
      search_dir = std::string(home) + search_dir.substr(1);
  }
  DIR *dir = ::opendir(search_dir.c_str());
  if (!dir) return {};
  std::vector<std::string> matches;
  while (dirent *entry = ::readdir(dir)) {
    const std::string name = entry->d_name;
    if (name == "." || name == "..") continue;
    if (!name.empty() && name[0] == '.' && (name_part.empty() || name_part[0] != '.'))
      continue;
    if (!starts_with(name, name_part)) continue;
    const std::string full_path = search_dir + (search_dir.back() == '/' ? "" : "/") + name;
    struct stat st{};
    if (::stat(full_path.c_str(), &st) == 0 && S_ISDIR(st.st_mode))
      matches.push_back(dir_part + name + "/");
  }
  ::closedir(dir);
  std::sort(matches.begin(), matches.end());
  return matches;
}

std::vector<std::string> complete_make_targets(const std::string &prefix) {
  std::vector<std::string> targets;
  for (const char *filename : {"GNUmakefile", "makefile", "Makefile"}) {
    std::ifstream file(filename);
    if (!file) continue;
    std::string line;
    while (std::getline(file, line)) {
      if (line.empty() || line[0] == ' ' || line[0] == '\t' || line[0] == '#')
        continue;
      const size_t colon = line.find(':');
      if (colon == std::string::npos || colon == 0) continue;
      if (colon + 1 < line.size() && line[colon + 1] == '=') continue;
      std::istringstream lhs(line.substr(0, colon));
      std::string target;
      while (lhs >> target) {
        if (target.empty() || target[0] == '.') continue;
        if (target.find('$') != std::string::npos || target.find('%') != std::string::npos)
          continue;
        if (starts_with(target, prefix))
          targets.push_back(target);
      }
    }
    break;
  }
  std::sort(targets.begin(), targets.end());
  targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
  return targets;
}

std::string find_subcommand(const std::vector<std::string> &words, size_t cword) {
  for (size_t i = 1; i < words.size() && i < cword; ++i) {
    if (!words[i].empty() && words[i][0] != '-')
      return words[i];
  }
  return {};
}

std::optional<std::vector<std::string>> complete_git(
    const std::string &prefix,
    const std::vector<std::string> &words,
    size_t cword) {
  const std::string sub = find_subcommand(words, cword);
  if (sub.empty()) {
    if (!prefix.empty() && prefix[0] == '-') {
      return filter_prefix({"-C", "-c", "--version", "--help", "--no-pager", "--bare"}, prefix);
    }
    return filter_prefix({
        "add", "am", "bisect", "branch", "checkout", "cherry-pick", "clean",
        "clone", "commit", "diff", "fetch", "grep", "init", "log", "merge",
        "mv", "pull", "push", "rebase", "reset", "restore", "revert", "rm",
        "show", "stash", "status", "switch", "tag", "worktree"
    }, prefix);
  }
  if (!prefix.empty() && prefix[0] == '-') {
    if (sub == "commit")
      return filter_prefix({"-a", "--all", "-m", "--message", "--amend", "--no-edit", "-s", "--signoff", "-v", "--verbose"}, prefix);
    if (sub == "add")
      return filter_prefix({"-A", "--all", "-p", "--patch", "-u", "--update", "-f", "--force", "-n", "--dry-run"}, prefix);
    if (sub == "log")
      return filter_prefix({"--oneline", "--graph", "--decorate", "--all", "--stat", "-p", "--patch", "-n"}, prefix);
    if (sub == "diff")
      return filter_prefix({"--staged", "--cached", "--stat", "--name-only", "--name-status", "--word-diff"}, prefix);
    if (sub == "push" || sub == "pull")
      return filter_prefix({"-u", "--set-upstream", "-f", "--force", "--force-with-lease", "--tags", "--rebase", "--no-rebase"}, prefix);
    if (sub == "branch")
      return filter_prefix({"-a", "--all", "-r", "--remotes", "-d", "-D", "-m", "-M", "--show-current", "-v"}, prefix);
    if (sub == "checkout" || sub == "switch")
      return filter_prefix({"-b", "-B", "-c", "-C", "--detach", "--track", "-f", "--force"}, prefix);
    if (sub == "reset")
      return filter_prefix({"--soft", "--mixed", "--hard", "--merge", "--keep"}, prefix);
    if (sub == "status")
      return filter_prefix({"-s", "--short", "-b", "--branch", "--porcelain", "-u"}, prefix);
    return filter_prefix({"-h", "--help", "-q", "--quiet", "-v", "--verbose"}, prefix);
  }
  if (sub == "checkout" || sub == "switch" || sub == "merge" ||
      sub == "rebase" || sub == "branch" || sub == "cherry-pick" ||
      sub == "show" || sub == "tag") {
    auto refs = git_refs(prefix);
    if (!refs.empty()) return refs;
  }
  if (sub == "stash") {
    return filter_prefix({"push", "pop", "apply", "list", "show", "drop", "clear", "branch"}, prefix);
  }
  return std::nullopt;
}

} // namespace

std::optional<std::vector<std::string>> builtin_context_completions(
    const std::string &command,
    const std::string &prefix,
    const std::vector<std::string> &words,
    size_t cword) {
  if (command == "git")
    return complete_git(prefix, words, cword);

  if (command == "cd" || command == "pushd")
    return complete_directories(prefix);

  if (command == "make" || command == "gmake") {
    if (!prefix.empty() && prefix[0] == '-')
      return filter_prefix({"-j", "-C", "-f", "-k", "-n", "-B", "-s", "--dry-run", "--always-make"}, prefix);
    auto targets = complete_make_targets(prefix);
    if (!targets.empty()) return targets;
    return std::nullopt;
  }

  if (command == "pacman") {
    if (cword == 1 || (!prefix.empty() && prefix[0] == '-')) {
      return filter_prefix({
          "-S", "-Syu", "-Syyu", "-Ss", "-Si", "-Sc", "-Scc",
          "-R", "-Rs", "-Rns", "-Q", "-Qe", "-Qi", "-Ql", "-Qo", "-Qs",
          "-U", "-F", "--noconfirm", "--needed", "--help"
      }, prefix);
    }
    return std::nullopt;
  }

  if (command == "docker") {
    const std::string sub = find_subcommand(words, cword);
    if (sub.empty()) {
      return filter_prefix({
          "build", "compose", "container", "cp", "exec", "image", "images",
          "info", "inspect", "kill", "login", "logout", "logs", "network",
          "ps", "pull", "push", "restart", "rm", "rmi", "run", "start",
          "stats", "stop", "system", "tag", "version", "volume"
      }, prefix);
    }
    if (sub == "compose")
      return filter_prefix({"up", "down", "build", "logs", "ps", "exec", "restart", "pull", "stop", "start"}, prefix);
    if (sub == "system")
      return filter_prefix({"df", "events", "info", "prune"}, prefix);
    if (!prefix.empty() && prefix[0] == '-')
      return filter_prefix({"-d", "-it", "--rm", "--name", "-p", "-v", "-e", "--env", "--network", "-f", "--help"}, prefix);
    return std::nullopt;
  }

  if (command == "systemctl") {
    const std::string sub = find_subcommand(words, cword);
    if (sub.empty()) {
      if (!prefix.empty() && prefix[0] == '-')
        return filter_prefix({"--user", "--system", "--type", "--state", "--no-pager", "--now", "--help"}, prefix);
      return filter_prefix({
          "status", "start", "stop", "restart", "reload", "enable", "disable",
          "mask", "unmask", "is-active", "is-enabled", "list-units",
          "list-unit-files", "daemon-reload", "cat", "edit", "show"
      }, prefix);
    }
    if (!prefix.empty() && prefix[0] == '-')
      return filter_prefix({"--user", "--now", "--no-pager", "--full", "-l", "--lines"}, prefix);
    return std::nullopt;
  }

  return std::nullopt;
}
