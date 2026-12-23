#include "ai/behavior_tree.h"

#include <stdexcept>
#include <utility>

namespace neon {
namespace ai {

void Blackboard::set(const std::string& key, bool value) {
    std::scoped_lock lock(mutex_);
    values_[key] = value;
}

void Blackboard::set(const std::string& key, f32 value) {
    std::scoped_lock lock(mutex_);
    values_[key] = value;
}

void Blackboard::set(const std::string& key, const std::string& value) {
    std::scoped_lock lock(mutex_);
    values_[key] = value;
}

void Blackboard::set(const std::string& key, const char* value) {
    set(key, std::string(value ? value : ""));
}

void Blackboard::erase(const std::string& key) {
    std::scoped_lock lock(mutex_);
    values_.erase(key);
}

void Blackboard::clear() {
    std::scoped_lock lock(mutex_);
    values_.clear();
}

bool Blackboard::contains(const std::string& key) const {
    std::scoped_lock lock(mutex_);
    return values_.find(key) != values_.end();
}

bool Blackboard::get_bool(const std::string& key, bool fallback) const {
    std::scoped_lock lock(mutex_);
    const auto it = values_.find(key);
    if (it == values_.end()) return fallback;
    if (const auto* value = std::get_if<bool>(&it->second)) return *value;
    return fallback;
}

f32 Blackboard::get_number(const std::string& key, f32 fallback) const {
    std::scoped_lock lock(mutex_);
    const auto it = values_.find(key);
    if (it == values_.end()) return fallback;
    if (const auto* value = std::get_if<f32>(&it->second)) return *value;
    return fallback;
}

std::string Blackboard::get_string(const std::string& key, const std::string& fallback) const {
    std::scoped_lock lock(mutex_);
    const auto it = values_.find(key);
    if (it == values_.end()) return fallback;
    if (const auto* value = std::get_if<std::string>(&it->second)) return *value;
    return fallback;
}

NodeStatus Sequence::tick(Blackboard& blackboard) {
    for (auto& child : children_) {
        if (!child) return NodeStatus::Failure;
        const NodeStatus status = child->tick(blackboard);
        if (status == NodeStatus::Running) return NodeStatus::Running;
        if (status == NodeStatus::Failure) return NodeStatus::Failure;
    }
    return NodeStatus::Success;
}

NodeStatus Selector::tick(Blackboard& blackboard) {
    for (auto& child : children_) {
        if (!child) return NodeStatus::Failure;
        const NodeStatus status = child->tick(blackboard);
        if (status == NodeStatus::Running) return NodeStatus::Running;
        if (status == NodeStatus::Success) return NodeStatus::Success;
    }
    return NodeStatus::Failure;
}

NodeStatus Condition::tick(Blackboard& blackboard) {
    return predicate_(blackboard) ? NodeStatus::Success : NodeStatus::Failure;
}

NodeStatus Inverter::tick(Blackboard& blackboard) {
    const NodeStatus status = child_->tick(blackboard);
    if (status == NodeStatus::Success) return NodeStatus::Failure;
    if (status == NodeStatus::Failure) return NodeStatus::Success;
    return NodeStatus::Running;
}

void BehaviorTree::set_root(NodePtr root) {
    if (!root) throw std::invalid_argument("behavior tree root cannot be null");
    root_ = std::move(root);
}

NodeStatus BehaviorTree::tick(Blackboard& blackboard) {
    if (!root_) return NodeStatus::Failure;
    return root_->tick(blackboard);
}

} // namespace ai
} // namespace neon
