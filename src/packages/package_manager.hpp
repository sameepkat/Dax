#pragma once

#include <optional>
#include <string>
#include <vector>

struct DaxPackageState {
  std::string active_theme = "dax";
  std::vector<std::string> enabled_addons;
  std::vector<std::string> taps;
};

struct InstalledPackage {
  std::string name;
  std::string type; // "theme", "addon", or "completion"
  std::string version;
  std::string author;
  std::string description;
  std::string entry;
  std::string path;
  std::string repo_url;
  std::vector<std::string> requires_bins;
  bool enabled = false;
};

struct MarketplaceItem {
  std::string name;
  std::string repo;
  std::string type; // "theme", "addon", or "completion"
  std::string author;
  std::string description;
  std::vector<std::string> tags;
  std::vector<std::string> requires_bins;
  std::string tap_name;
  bool installed = false;
};

struct PackageResult {
  bool ok = false;
  std::string message;
};

// XDG paths
std::string dax_config_dir();
std::string dax_data_dir();
std::string dax_state_path();
std::string dax_packages_dir();
std::string dax_taps_dir();

// Validation & normalization
bool is_safe_package_name(const std::string &name);
bool command_exists_in_path(const std::string &cmd);
std::string normalize_repo_url(const std::string &spec);
std::string default_tap_repo();

// State management (~/.config/dax/state.conf)
DaxPackageState load_package_state();
bool save_package_state(const DaxPackageState &state);

// Installed package discovery & lifecycle
std::vector<InstalledPackage> list_installed_packages();
PackageResult install_package(const std::string &spec,
                              const std::string &ref = "",
                              bool enable_after_install = true);
PackageResult remove_package(const std::string &name);
PackageResult update_package(const std::string &name);
PackageResult update_all_packages();
PackageResult set_package_enabled(const std::string &name, bool enabled);
PackageResult set_active_theme(const std::string &theme_name);

// Tap / marketplace management
PackageResult tap_add(const std::string &spec);
PackageResult tap_remove(const std::string &spec_or_dir);
PackageResult tap_refresh_all();
std::vector<MarketplaceItem> load_marketplace_items();

// Runtime loader (loads state, enabled addons, theme packages, and active theme)
void load_dax_packages_into_runtime();
