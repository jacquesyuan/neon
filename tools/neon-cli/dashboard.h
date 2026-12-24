#pragma once

#include <string>
#include <vector>

namespace neon::cli {

// Interactive editor-style terminal dashboard. Use --json for a non-interactive
// scene/capability snapshot suitable for scripts and CI.
int dashboard_command(const std::vector<std::string>& args);

} // namespace neon::cli
