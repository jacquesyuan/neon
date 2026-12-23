// =============================================================================
// NEON Engine - process / environment queries
// =============================================================================
#pragma once

#include <cstdint>
#include <string>

namespace neon {
namespace process {

int pid();
unsigned int hw_concurrency();   // physical+logical cores reported by the OS
unsigned long long process_memory_usage_bytes(); // resident set size
unsigned long long total_physical_memory_bytes();
double cpu_load();               // 0..1 approximate system load (best effort)

bool has_env(const std::string& name);
std::string get_env(const std::string& name, const std::string& fallback = "");

} // namespace process
} // namespace neon
