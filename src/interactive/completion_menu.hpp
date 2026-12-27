#pragma once

#include <optional>
#include <string>
#include <vector>

struct CompletionMenuItem {
  std::string value;
  std::string description;
};

// Parse "value\tdescription" (or plain "value") into a CompletionMenuItem.
CompletionMenuItem parse_completion_menu_item(const std::string &raw);

// Run an interactive inline completion menu allowing arrow/Tab navigation.
// Returns the selected item's value on Enter, or std::nullopt if cancelled.
std::optional<std::string> run_completion_menu(
    const std::vector<CompletionMenuItem> &items,
    int terminal_rows,
    int terminal_cols);
