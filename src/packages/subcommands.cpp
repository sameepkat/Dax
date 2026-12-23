#include "subcommands.hpp"

#include "janet_runtime.hpp"
#include "package_manager.hpp"
#include "tui.hpp"

#include <iostream>
#include <string>
#include <unistd.h>
#include <vector>

bool is_dax_subcommand(const std::string &name) {
  return name == "theme" || name == "addons" || name == "plugins" ||
         name == "market" || name == "browse" || name == "install" ||
         name == "remove" || name == "update" || name == "enable" ||
         name == "disable" || name == "tap";
}

int run_dax_subcommand(const std::vector<std::string> &args, bool interactive_reload) {
  if (args.empty()) return 1;
  const std::string &sub = args[0];

  const bool owns_janet = !interactive_reload;
  if (owns_janet) {
    janet_runtime_start();
    load_dax_packages_into_runtime();
  }

  auto finish = [&](int code) {
    if (interactive_reload) {
      load_dax_packages_into_runtime();
    } else if (owns_janet) {
      janet_runtime_stop();
    }
    return code;
  };

  if (sub == "theme") {
    if (args.size() >= 2) {
      if (args[1] == "list") {
        const std::string active = load_package_state().active_theme;
        for (const auto &t : janet_available_themes()) {
          std::cout << (t.name == active ? "* " : "  ") << t.name;
          if (!t.description.empty()) std::cout << " - " << t.description;
          std::cout << '\n';
        }
        return finish(0);
      }
      auto res = set_active_theme(args[1]);
      (res.ok ? std::cout : std::cerr) << res.message << '\n';
      return finish(res.ok ? 0 : 1);
    }
    return finish(run_theme_tui());
  }

  if (sub == "addons" || sub == "plugins") {
    if (args.size() >= 2 && args[1] == "list") {
      for (const auto &p : list_installed_packages()) {
        std::cout << (p.enabled ? "[x] " : "[ ] ") << p.name << " (" << p.type << ")";
        if (!p.description.empty()) std::cout << " - " << p.description;
        std::cout << '\n';
      }
      return finish(0);
    }
    return finish(run_addons_tui());
  }

  if (sub == "market" || sub == "browse") {
    if (args.size() >= 2 && args[1] == "refresh") {
      auto res = tap_refresh_all();
      (res.ok ? std::cout : std::cerr) << res.message << '\n';
      return finish(res.ok ? 0 : 1);
    }
    return finish(run_market_tui());
  }

  if (sub == "install") {
    std::string spec;
    std::string ref;
    bool yes = false;
    for (size_t i = 1; i < args.size(); ++i) {
      if (args[i] == "-y" || args[i] == "--yes") yes = true;
      else if (args[i] == "--ref" && i + 1 < args.size()) ref = args[++i];
      else if (spec.empty()) spec = args[i];
    }
    if (spec.empty()) {
      std::cerr << "Usage: dax install <owner/repo | url> [--ref <ref>] [-y]\n";
      return finish(2);
    }
    if (!yes && ::isatty(STDIN_FILENO)) {
      std::cout << "Install " << normalize_repo_url(spec)
                << (ref.empty() ? "" : " (ref: " + ref + ")")
                << "?\nNote: Dax add-ons and themes run Janet code on startup. Proceed? [y/N] ";
      std::cout.flush();
      std::string reply;
      std::getline(std::cin, reply);
      if (reply.empty() || (reply[0] != 'y' && reply[0] != 'Y')) {
        std::cout << "Cancelled.\n";
        return finish(1);
      }
    }
    auto res = install_package(spec, ref, true);
    (res.ok ? std::cout : std::cerr) << res.message << '\n';
    return finish(res.ok ? 0 : 1);
  }

  if (sub == "remove") {
    if (args.size() < 2) {
      std::cerr << "Usage: dax remove <name>\n";
      return finish(2);
    }
    auto res = remove_package(args[1]);
    (res.ok ? std::cout : std::cerr) << res.message << '\n';
    return finish(res.ok ? 0 : 1);
  }

  if (sub == "update") {
    auto res = (args.size() >= 2) ? update_package(args[1]) : update_all_packages();
    (res.ok ? std::cout : std::cerr) << res.message << '\n';
    return finish(res.ok ? 0 : 1);
  }

  if (sub == "enable" || sub == "disable") {
    if (args.size() < 2) {
      std::cerr << "Usage: dax " << sub << " <name>\n";
      return finish(2);
    }
    auto res = set_package_enabled(args[1], sub == "enable");
    (res.ok ? std::cout : std::cerr) << res.message << '\n';
    return finish(res.ok ? 0 : 1);
  }

  if (sub == "tap") {
    const std::string action = args.size() >= 2 ? args[1] : "list";
    if (action == "list") {
      for (const auto &t : load_package_state().taps)
        std::cout << t << '\n';
      return finish(0);
    }
    if (action == "add" && args.size() >= 3) {
      auto res = tap_add(args[2]);
      (res.ok ? std::cout : std::cerr) << res.message << '\n';
      return finish(res.ok ? 0 : 1);
    }
    if (action == "remove" && args.size() >= 3) {
      auto res = tap_remove(args[2]);
      (res.ok ? std::cout : std::cerr) << res.message << '\n';
      return finish(res.ok ? 0 : 1);
    }
    if (action == "refresh") {
      auto res = tap_refresh_all();
      (res.ok ? std::cout : std::cerr) << res.message << '\n';
      return finish(res.ok ? 0 : 1);
    }
    std::cerr << "Usage: dax tap [list | add <owner/repo> | remove <name> | refresh]\n";
    return finish(2);
  }

  std::cerr << "dax: unknown subcommand: " << sub << '\n';
  return finish(2);
}
