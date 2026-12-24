// =============================================================================
// NEON Engine - type-safe synchronous event bus
// =============================================================================
#pragma once

#include "core/types.h"

#include <functional>
#include <mutex>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace neon {
namespace events {

struct Subscription {
    u64 id = 0;
    std::type_index event_type{typeid(void)};

    bool valid() const { return id != 0; }
    bool operator==(const Subscription& other) const {
        return id == other.id && event_type == other.event_type;
    }
};

// Immediate, synchronous event dispatch. Each event type has independent
// subscribers. Publication uses a snapshot of callbacks; registration changes
// affect subsequent publications, not the snapshot currently being invoked.
class EventBus {
public:
    template <typename T, typename F>
    Subscription subscribe(F&& handler) {
        using Handler = std::decay_t<F>;
        return subscribe_impl(
            std::type_index(typeid(T)),
            [handler = Handler(std::forward<F>(handler))](const void* payload) mutable {
                handler(*static_cast<const T*>(payload));
            });
    }

    template <typename T>
    void publish(const T& event) {
        publish_impl(std::type_index(typeid(T)), &event);
    }

    void unsubscribe(const Subscription& subscription);
    void clear();

    template <typename T>
    usize subscriber_count() const {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = handlers_.find(std::type_index(typeid(T)));
        return it == handlers_.end() ? 0 : it->second.size();
    }

private:
    using Callback = std::function<void(const void*)>;
    struct Entry {
        u64 id;
        Callback callback;
    };

    Subscription subscribe_impl(std::type_index type, Callback callback);
    void publish_impl(std::type_index type, const void* payload);

    mutable std::mutex mutex_;
    std::unordered_map<std::type_index, std::vector<Entry>> handlers_;
    u64 next_id_ = 1;
};

} // namespace events
} // namespace neon
