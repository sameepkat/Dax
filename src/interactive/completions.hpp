#pragma once

#include <optional>
#include <string>
#include <vector>

std::optional<std::vector<std::string>> builtin_context_completions(
    const std::string &command,
    const std::string &prefix,
    const std::vector<std::string> &words,
    size_t cword);
