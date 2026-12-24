#include "core/config.h"

#include "core/platform/fs.h"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <sstream>

namespace neon {
namespace {

std::string trim(const std::string& value) {
    size_t first = 0;
    size_t last = value.size();
    while (first < last && std::isspace(static_cast<unsigned char>(value[first]))) ++first;
    while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1]))) --last;
    return value.substr(first, last - first);
}

bool parse_i64(const std::string& text, int64_t& result) {
    if (text.empty()) return false;
    errno = 0;
    char* end = nullptr;
    const long long value = std::strtoll(text.c_str(), &end, 10);
    if (errno == ERANGE || end == text.c_str() || !end || *end != '\0') return false;
    result = static_cast<int64_t>(value);
    return true;
}

bool parse_double(const std::string& text, double& result) {
    if (text.empty()) return false;
    errno = 0;
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (errno == ERANGE || end == text.c_str() || !end || *end != '\0' ||
        !std::isfinite(value))
        return false;
    result = value;
    return true;
}

} // namespace

bool Config::get_bool(const std::string& key, bool def) const {
    std::scoped_lock lock(mtx_);
    const auto it = data_.find(key);
    if (it == data_.end()) return def;
    std::string value = it->second;
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value == "true" || value == "1" || value == "yes" || value == "on";
}

int Config::get_int(const std::string& key, int def) const {
    std::scoped_lock lock(mtx_);
    const auto it = data_.find(key);
    if (it == data_.end()) return def;
    int64_t value = 0;
    if (!parse_i64(it->second, value) || value < std::numeric_limits<int>::min() ||
        value > std::numeric_limits<int>::max())
        return def;
    return static_cast<int>(value);
}

int64_t Config::get_int64(const std::string& key, int64_t def) const {
    std::scoped_lock lock(mtx_);
    const auto it = data_.find(key);
    if (it == data_.end()) return def;
    int64_t value = 0;
    return parse_i64(it->second, value) ? value : def;
}

float Config::get_float(const std::string& key, float def) const {
    std::scoped_lock lock(mtx_);
    const auto it = data_.find(key);
    if (it == data_.end()) return def;
    double value = 0;
    if (!parse_double(it->second, value) || value < -std::numeric_limits<float>::max() ||
        value > std::numeric_limits<float>::max())
        return def;
    return static_cast<float>(value);
}

double Config::get_double(const std::string& key, double def) const {
    std::scoped_lock lock(mtx_);
    const auto it = data_.find(key);
    if (it == data_.end()) return def;
    double value = 0;
    return parse_double(it->second, value) ? value : def;
}

std::string Config::get_string(const std::string& key, const std::string& def) const {
    std::scoped_lock lock(mtx_);
    const auto it = data_.find(key);
    return it == data_.end() ? def : it->second;
}

void Config::set_bool(const std::string& key, bool value) { set_string(key, value ? "true" : "false"); }
void Config::set_int(const std::string& key, int value) { set_string(key, std::to_string(value)); }
void Config::set_int64(const std::string& key, int64_t value) { set_string(key, std::to_string(value)); }
void Config::set_float(const std::string& key, float value) { set_string(key, std::to_string(value)); }
void Config::set_double(const std::string& key, double value) { set_string(key, std::to_string(value)); }

void Config::set_string(const std::string& key, const std::string& value) {
    std::scoped_lock lock(mtx_);
    data_[key] = value;
}

bool Config::contains(const std::string& key) const {
    std::scoped_lock lock(mtx_);
    return data_.find(key) != data_.end();
}

void Config::remove(const std::string& key) {
    std::scoped_lock lock(mtx_);
    data_.erase(key);
}

void Config::clear() {
    std::scoped_lock lock(mtx_);
    data_.clear();
}

bool Config::load(const std::string& path) {
    std::string content;
    if (!fs::read_file(path, content)) return false;

    std::vector<std::pair<std::string, std::string>> loaded;
    std::stringstream stream(content);
    std::string line;
    while (std::getline(stream, line)) {
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#' || cleaned[0] == ';') continue;
        const auto equals = cleaned.find('=');
        if (equals == std::string::npos) return false;
        const std::string key = trim(cleaned.substr(0, equals));
        if (key.empty()) return false;
        loaded.emplace_back(key, trim(cleaned.substr(equals + 1)));
    }

    std::scoped_lock lock(mtx_);
    for (const auto& item : loaded) data_[item.first] = item.second;
    return true;
}

bool Config::save(const std::string& path) const {
    std::vector<std::pair<std::string, std::string>> sorted;
    {
        std::scoped_lock lock(mtx_);
        sorted.assign(data_.begin(), data_.end());
    }
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });

    std::string output = "# NEON Engine configuration\n";
    for (const auto& item : sorted) output += item.first + " = " + item.second + "\n";
    return fs::write_file(path, output);
}

std::vector<std::pair<std::string, std::string>> Config::entries() const {
    std::scoped_lock lock(mtx_);
    std::vector<std::pair<std::string, std::string>> result(data_.begin(), data_.end());
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });
    return result;
}

} // namespace neon
