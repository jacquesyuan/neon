#include "events/event_bus.h"

#include <algorithm>

namespace neon {
namespace events {

Subscription EventBus::subscribe_impl(std::type_index type, Callback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    const u64 id = next_id_++;
    handlers_[type].push_back(Entry{id, std::move(callback)});
    return Subscription{id, type};
}

void EventBus::publish_impl(std::type_index type, const void* payload) {
    std::vector<Callback> callbacks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = handlers_.find(type);
        if (it == handlers_.end()) return;
        callbacks.reserve(it->second.size());
        for (const auto& entry : it->second) callbacks.push_back(entry.callback);
    }

    // Do not hold the registry lock while user code runs. This permits
    // callbacks to subscribe, unsubscribe, or publish recursively.
    for (auto& callback : callbacks) callback(payload);
}

void EventBus::unsubscribe(const Subscription& subscription) {
    if (!subscription.valid()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = handlers_.find(subscription.event_type);
    if (it == handlers_.end()) return;
    auto& entries = it->second;
    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                 [&](const Entry& entry) {
                                     return entry.id == subscription.id;
                                 }),
                  entries.end());
    if (entries.empty()) handlers_.erase(it);
}

void EventBus::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    handlers_.clear();
}

} // namespace events
} // namespace neon
