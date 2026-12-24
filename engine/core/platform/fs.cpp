#include "core/platform/fs.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#define NEON_MKDIR(p) _mkdir(p)
#define NEON_STAT _stat
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <unistd.h>
#include <errno.h>
#define NEON_STAT stat
#endif

namespace neon {
namespace fs {

static std::string clean_sep(std::string p) {
    for (char& c : p) if (c == '\\') c = '/';
    // collapse double slashes (but not the leading // for absolute network paths - keep simple)
    std::string out;
    out.reserve(p.size());
    bool last_slash = false;
    for (char c : p) {
        if (c == '/') {
            if (last_slash) continue;
            last_slash = true;
        } else last_slash = false;
        out += c;
    }
    return out;
}

std::string normalize(const std::string& path) {
    std::string p = clean_sep(path);
    std::vector<std::string> parts;
    std::stringstream ss(p);
    std::string item;
    bool abs = !p.empty() && p[0] == '/';
    while (std::getline(ss, item, '/')) {
        if (item.empty() || item == ".") continue;
        if (item == "..") {
            if (!parts.empty() && parts.back() != "..") parts.pop_back();
            else if (!abs) parts.push_back("..");
        } else parts.push_back(item);
    }
    std::string out = abs ? "/" : "";
    for (size_t i = 0; i < parts.size(); i++) {
        out += parts[i];
        if (i + 1 < parts.size()) out += "/";
    }
    if (out.empty()) {
        out.clear();
        out.push_back('.');
    }
    return out;
}

std::string join(const std::string& a, const std::string& b) {
    if (a.empty()) return normalize(b);
    if (b.empty()) return normalize(a);
    char la = a.back(), fb = b[0];
    if (la == '/' && fb == '/') return normalize(a + b.substr(1));
    if (la == '/' || fb == '/') return normalize(a + b);
    return normalize(a + "/" + b);
}

std::string dirname(const std::string& path) {
    std::string p = normalize(path);
    auto pos = p.find_last_of('/');
    if (pos == std::string::npos) return ".";
    if (pos == 0) return "/";
    return p.substr(0, pos);
}

std::string basename(const std::string& path) {
    std::string p = normalize(path);
    auto pos = p.find_last_of('/');
    return pos == std::string::npos ? p : p.substr(pos + 1);
}

std::string stem(const std::string& path) {
    std::string b = basename(path);
    auto pos = b.find_last_of('.');
    if (pos == std::string::npos) return b;
    return b.substr(0, pos);
}

std::string ext(const std::string& path) {
    std::string b = basename(path);
    auto pos = b.find_last_of('.');
    if (pos == std::string::npos) return "";
    return b.substr(pos); // includes dot
}

std::string absolute(const std::string& path) {
    if (!path.empty() && path[0] == '/') return normalize(path);
    return normalize(join(cwd(), path));
}

bool exists(const std::string& path) {
#ifdef _WIN32
    return _access(path.c_str(), 0) == 0;
#else
    return ::access(path.c_str(), F_OK) == 0;
#endif
}

FileStat stat(const std::string& path) {
    FileStat fs;
#ifdef _WIN32
    struct _stat s;
    if (_stat(path.c_str(), &s) != 0) return fs;
    fs.exists = true;
    fs.is_dir = (_S_IFDIR & s.st_mode) != 0;
    fs.size = s.st_size;
    fs.mtime_ns = static_cast<int64_t>(s.st_mtime) * 1000000000LL;
#else
    struct stat s;
    if (::stat(path.c_str(), &s) != 0) return fs;
    fs.exists = true;
    fs.is_dir = S_ISDIR(s.st_mode);
    fs.size = s.st_size;
    fs.mtime_ns = static_cast<int64_t>(s.st_mtime) * 1000000000LL;
#endif
    return fs;
}

bool is_dir(const std::string& path) { return stat(path).is_dir; }
bool is_file(const std::string& path) {
    FileStat s = stat(path);
    return s.exists && !s.is_dir;
}

bool make_dirs(const std::string& path) {
    std::string p = normalize(path);
    if (p.empty() || p == "/") return true;
    std::string cur;
    bool abs = p[0] == '/';
    if (abs) cur = "/";
    std::stringstream ss(p);
    std::string item;
    while (std::getline(ss, item, '/')) {
        if (item.empty()) continue;
        cur = cur.empty() ? item : join(cur, item);
        if (!exists(cur)) {
#ifdef _WIN32
            if (_mkdir(cur.c_str()) != 0) return false;
#else
            if (::mkdir(cur.c_str(), 0755) != 0) return false;
#endif
        }
    }
    return true;
}

bool remove(const std::string& path) {
    if (!exists(path)) return true;
    if (is_dir(path)) {
#ifdef _WIN32
        return RemoveDirectoryA(path.c_str()) != 0;
#else
        return ::rmdir(path.c_str()) == 0;
#endif
    }
#ifdef _WIN32
    return DeleteFileA(path.c_str()) != 0;
#else
    return ::remove(path.c_str()) == 0;
#endif
}

bool remove_all(const std::string& path) {
    if (!exists(path)) return true;
    if (!is_dir(path)) return remove(path);
    for (auto& f : list_dir(path, true)) {
        if (f == "." || f == "..") continue;
        if (!remove_all(join(path, f))) return false;
    }
    return remove(path);
}

bool copy_file(const std::string& src, const std::string& dst, bool overwrite) {
    if (!overwrite && exists(dst)) return false;
    make_dirs(dirname(dst));
    std::ifstream in(src, std::ios::binary);
    if (!in) return false;
    std::ofstream out(dst, std::ios::binary);
    if (!out) return false;
    out << in.rdbuf();
    return static_cast<bool>(out);
}

std::vector<std::string> list_dir(const std::string& path, bool include_dirs) {
    std::vector<std::string> out;
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((path + "/*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        std::string name = fd.cFileName;
        if (name == "." || name == "..") continue;
        bool d = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (d && !include_dirs) continue;
        out.push_back(name);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR* dir = ::opendir(path.c_str());
    if (!dir) return out;
    struct dirent* e;
    while ((e = ::readdir(dir)) != nullptr) {
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        bool d = (e->d_type == DT_DIR) ||
                 (e->d_type == DT_UNKNOWN && is_dir(join(path, name)));
        if (d && !include_dirs) continue;
        out.push_back(name);
    }
    ::closedir(dir);
#endif
    std::sort(out.begin(), out.end());
    return out;
}

bool read_file(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    in.seekg(0, std::ios::end);
    std::streamoff sz = in.tellg();
    in.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(sz));
    if (sz > 0) in.read(reinterpret_cast<char*>(out.data()), sz);
    return true;
}

bool write_file(const std::string& path, const std::string& data, bool append) {
    make_dirs(dirname(path));
    std::ofstream out(path, append ? (std::ios::binary | std::ios::app) : std::ios::binary);
    if (!out) return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

bool write_file(const std::string& path, const std::vector<uint8_t>& data) {
    make_dirs(dirname(path));
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    if (!data.empty())
        out.write(reinterpret_cast<const char*>(data.data()),
                  static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

std::string cwd() {
#ifdef _WIN32
    char buf[1024];
    GetCurrentDirectoryA(sizeof(buf), buf);
    return normalize(buf);
#else
    char buf[4096];
    return normalize(::getcwd(buf, sizeof(buf)) ? buf : ".");
#endif
}

std::string exe_dir() {
#ifdef _WIN32
    char buf[1024];
    GetModuleFileNameA(nullptr, buf, sizeof(buf));
    return dirname(buf);
#else
    char buf[4096];
    ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) { buf[n] = 0; return dirname(buf); }
    return ".";
#endif
}

std::string temp_dir() {
#ifdef _WIN32
    char buf[1024];
    GetTempPathA(sizeof(buf), buf);
    return normalize(buf);
#else
    const char* t = ::getenv("TMPDIR");
    return normalize(t ? t : "/tmp");
#endif
}

std::vector<std::string> glob(const std::string& pattern) {
    // Support a single trailing wildcard and recursive "**". For simplicity and
    // determinism we implement: split into directory prefix + basename glob.
    std::vector<std::string> out;
    std::string p = normalize(pattern);
    auto pos = p.find_last_of('/');
    std::string dir = pos == std::string::npos ? "." : p.substr(0, pos);
    std::string pat = pos == std::string::npos ? p : p.substr(pos + 1);

    std::function<void(const std::string&, const std::string&)> walk =
        [&](const std::string& base, const std::string& match) {
            for (auto& f : list_dir(base, true)) {
                if (f == "." || f == "..") continue;
                std::string full = join(base, f);
                if (is_dir(full) && match == "**") {
                    walk(full, "**");
                    out.push_back(full);
                } else if (f == match || match == "*" || match == "**") {
                    out.push_back(full);
                }
            }
        };
    walk(dir, pat);
    return out;
}

} // namespace fs
} // namespace neon
