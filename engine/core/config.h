// =============================================================================
// NEON Engine - configuration store (flat key/value, INI-like persistence)
// =============================================================================
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace neon {

class Config {
public:
    // Retrieve a typed value, or the provided default if missing.
    bool        get_bool(const std::string& key, bool def = false) const;
    int         get_int(const std::string& key, int def = 0) const;
    int64_t     get_int64(const std::string& key, int64_t def = 0) const;
    float       get_float(const std::string& key, float def = 0.0f) const;
    double      get_double(const std::string& key, double def = 0.0) const;
    std::string get_string(const std::string& key, const std::string& def = "") const;

    void set_bool(const std::string& key, bool v);
    void set_int(const std::string& key, int v);
    void set_int64(const std::string& key, int64_t v);
    void set_float(const std::string& key, float v);
    void set_double(const std::string& key, double v);
    void set_string(const std::string& key, const std::string& v);

    bool contains(const std::string& key) const;
    void remove(const std::string& key);
    void clear();

    // Lines are "key = value". Lines starting with '#' or ';' are comments.
    // Returns false if the file could not be read/written.
    bool load(const std::string& path);
    bool save(const std::string& path) const;

    std::vector<std::pair<std::string, std::string>> entries() const;

private:
    mutable std::mutex mtx_;
    std::unordered_map<std::string, std::string> data_;
};

} // namespace neon
