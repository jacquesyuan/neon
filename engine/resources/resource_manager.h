// =============================================================================
// NEON Engine - typed resource loading and caching
// =============================================================================
#pragma once

#include "core/types.h"

#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <typeindex>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace neon {
namespace resources {

struct ResourceInfo {
    std::string path;
    usize size_bytes = 0;
    int64_t mtime_ns = 0;
};

template <typename T>
class ResourceHandle {
public:
    ResourceHandle() = default;
    explicit ResourceHandle(std::shared_ptr<const T> value) : value_(std::move(value)) {}

    const T& operator*() const { return *value_; }
    const T* operator->() const { return value_.get(); }
    const T* get() const { return value_.get(); }
    bool valid() const { return static_cast<bool>(value_); }
    explicit operator bool() const { return valid(); }
    long use_count() const { return value_.use_count(); }
    void reset() { value_.reset(); }

private:
    std::shared_ptr<const T> value_;
};

// Loads are cached by (path, resource type). The cache owns the resource while
// handles keep it alive; unloading the cache does not invalidate existing handles.
class ResourceManager {
public:
    template <typename T, typename Loader>
    ResourceHandle<T> load(const std::string& path, Loader&& loader) {
        using LoaderType = std::decay_t<Loader>;
        ResourceKey key{path, std::type_index(typeid(T))};
        std::lock_guard<std::mutex> lock(mutex_);

        const auto existing = entries_.find(key);
        if (existing != entries_.end())
            return ResourceHandle<T>(std::static_pointer_cast<const T>(existing->second.data));

        LoaderType typed_loader = std::forward<Loader>(loader);
        auto erased_loader = [typed_loader = std::move(typed_loader)](
                                 const std::string& loader_path) -> std::shared_ptr<void> {
            return typed_loader(loader_path);
        };
        auto data = erased_loader(path);
        if (!data) throw std::runtime_error("resource loader returned null: " + path);

        Entry entry;
        entry.path = path;
        entry.type = key.type;
        entry.data = data;
        entry.info = make_info(path);
        entry.loader = std::move(erased_loader);
        entries_.emplace(key, std::move(entry));
        return ResourceHandle<T>(std::static_pointer_cast<const T>(data));
    }

    ResourceHandle<std::string> load_text(const std::string& path);
    ResourceHandle<std::vector<u8>> load_bytes(const std::string& path);

    template <typename T>
    ResourceHandle<T> get(const std::string& path) const {
        ResourceKey key{path, std::type_index(typeid(T))};
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = entries_.find(key);
        if (it == entries_.end()) return {};
        return ResourceHandle<T>(std::static_pointer_cast<const T>(it->second.data));
    }

    // Reload every cached type for a path. Existing handles remain valid and
    // continue to reference the old resource until they are released.
    bool reload(const std::string& path);
    usize unload(const std::string& path);
    void clear();

    usize cached_count() const;
    bool contains(const std::string& path) const;
    ResourceInfo info(const std::string& path) const;

private:
    struct ResourceKey {
        std::string path;
        std::type_index type;
        bool operator==(const ResourceKey& other) const {
            return path == other.path && type == other.type;
        }
    };
    struct ResourceKeyHash {
        usize operator()(const ResourceKey& key) const {
            return std::hash<std::string>{}(key.path) ^
                   (std::hash<std::type_index>{}(key.type) << 1);
        }
    };
    struct Entry {
        std::string path;
        std::type_index type{typeid(void)};
        std::shared_ptr<void> data;
        ResourceInfo info;
        std::function<std::shared_ptr<void>(const std::string&)> loader;
    };

    static ResourceInfo make_info(const std::string& path);

    mutable std::mutex mutex_;
    std::unordered_map<ResourceKey, Entry, ResourceKeyHash> entries_;
};

} // namespace resources
} // namespace neon
