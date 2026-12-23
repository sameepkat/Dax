#pragma once

#include <string>
#include <vector>

bool is_dax_subcommand(const std::string &name);
int run_dax_subcommand(const std::vector<std::string> &args, bool interactive_reload);
