// =============================================================================
// NEON Engine - filesystem abstraction
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace neon {
namespace fs {

struct FileStat {
    bool exists = false;
    bool is_dir = false;
    int64_t size = 0;
    int64_t mtime_ns = 0;
};

// Path helpers (operate on POSIX/Windows separators uniformly).
std::string normalize(const std::string& path);
std::string join(const std::string& a, const std::string& b);
std::string dirname(const std::string& path);
std::string basename(const std::string& path);
std::string stem(const std::string& path);   // no extension
std::string ext(const std::string& path);     // includes dot
std::string absolute(const std::string& path);

bool exists(const std::string& path);
FileStat stat(const std::string& path);
bool is_dir(const std::string& path);
bool is_file(const std::string& path);

bool make_dirs(const std::string& path);     // recursive mkdir
bool remove(const std::string& path);
bool remove_all(const std::string& path);     // recursive delete
bool copy_file(const std::string& src, const std::string& dst, bool overwrite = true);

std::vector<std::string> list_dir(const std::string& path, bool include_dirs = true);

// Read / write whole files (binary safe). Returns false on error (errno set).
bool read_file(const std::string& path, std::string& out);
bool read_file(const std::string& path, std::vector<uint8_t>& out);
bool write_file(const std::string& path, const std::string& data, bool append = false);
bool write_file(const std::string& path, const std::vector<uint8_t>& data);

// Current working directory / executables.
std::string cwd();
std::string exe_dir();       // directory containing the running executable
std::string temp_dir();

// Glob support for engine asset discovery (supports * and ** patterns).
std::vector<std::string> glob(const std::string& pattern);

} // namespace fs
} // namespace neon
