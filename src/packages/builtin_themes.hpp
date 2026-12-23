#pragma once

#include "janet_runtime.hpp"

#include <vector>

// Returns the built-in Dax color schemes.
// Add new themes directly to the table in builtin_themes.cpp.
const std::vector<ThemeColors> &builtin_themes();
