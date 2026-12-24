#include "resources/resource_manager.h"

#include "core/platform/fs.h"

#include <stdexcept>

namespace neon {
namespace resources {

ResourceHandle<std::string> ResourceManager::load_text(const std::string& path) {
    return load<std::string>(path, [](const std::string& loader_path) {
        std::string contents;
        if (!fs::read_file(loader_path, contents))
            throw std::runtime_error("could not read text resource: " + loader_path);
        return std::make_shared<std::string>(std::move(contents));
    });
}

ResourceHandle<std::vector<u8>> ResourceManager::load_bytes(const std::string& path) {
    return load<std::vector<u8>>(path, [](const std::string& loader_path) {
        std::vector<u8> contents;
        if (!fs::read_file(loader_path, contents))
            throw std::runtime_error("could not read binary resource: " + loader_path);
        return std::make_shared<std::vector<u8>>(std::move(contents));
    });
}

ResourceInfo ResourceManager::make_info(const std::string& path) {
    const fs::FileStat stat = fs::stat(path);
    ResourceInfo info;
    info.path = path;
    info.size_bytes = stat.exists && stat.size > 0 ? static_cast<usize>(stat.size) : 0;
    info.mtime_ns = stat.mtime_ns;
    return info;
}

bool ResourceManager::reload(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    bool found = false;
    for (auto& item : entries_) {
        if (item.second.path != path) continue;
        found = true;
        auto data = item.second.loader(path);
        if (!data) throw std::runtime_error("resource reload returned null: " + path);
        item.second.data = std::move(data);
        item.second.info = make_info(path);
    }
    return found;
}

usize ResourceManager::unload(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    usize removed = 0;
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->second.path == path) {
            it = entries_.erase(it);
            ++removed;
        } else {
            ++it;
        }
    }
    return removed;
}

void ResourceManager::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
}

usize ResourceManager::cached_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_.size();
}

bool ResourceManager::contains(const std::string& path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& item : entries_) {
        if (item.second.path == path) return true;
    }
    return false;
}

ResourceInfo ResourceManager::info(const std::string& path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& item : entries_) {
        if (item.second.path == path) return item.second.info;
    }
    return ResourceInfo{path, 0, 0};
}

} // namespace resources
} // namespace neon
