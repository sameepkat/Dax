#pragma once

#include <deque>
#include <optional>
#include <string>
#include <vector>

struct FuzzyMatch {
  std::string text;
  int score = 0;
};

std::vector<FuzzyMatch> fuzzy_filter_history(
    const std::deque<std::string> &history,
    const std::string &query,
    size_t max_results = 8);

// Runs an interactive inline fuzzy history picker.
// Returns the selected command string on Enter, or std::nullopt if cancelled.
std::optional<std::string> run_fuzzy_history_search(
    const std::deque<std::string> &history,
    const std::string &initial_query,
    int terminal_rows,
    int terminal_cols);

// Append command metadata (timestamp, exit_code, duration_ms, cwd, command)
// to $XDG_DATA_HOME/dax/history_meta.tsv.
void record_history_metadata(
    const std::string &command,
    int exit_code,
    long long duration_ms);
