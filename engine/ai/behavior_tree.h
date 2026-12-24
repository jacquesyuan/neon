// =============================================================================
// NEON Engine - reusable behavior trees and blackboard
// =============================================================================
#pragma once

#include "core/types.h"

#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace neon {
namespace ai {

using BlackboardValue = std::variant<bool, f32, std::string>;

class Blackboard {
public:
    void set(const std::string& key, bool value);
    void set(const std::string& key, f32 value);
    void set(const std::string& key, const std::string& value);
    void set(const std::string& key, const char* value);
    void erase(const std::string& key);
    void clear();
    bool contains(const std::string& key) const;

    bool get_bool(const std::string& key, bool fallback = false) const;
    f32 get_number(const std::string& key, f32 fallback = 0.0f) const;
    std::string get_string(const std::string& key, const std::string& fallback = {}) const;

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, BlackboardValue> values_;
};

enum class NodeStatus { Success, Failure, Running };

class BehaviorNode {
public:
    virtual ~BehaviorNode() = default;
    virtual NodeStatus tick(Blackboard& blackboard) = 0;
};

using NodePtr = std::unique_ptr<BehaviorNode>;

class Sequence final : public BehaviorNode {
public:
    Sequence() = default;
    explicit Sequence(std::vector<NodePtr> children) : children_(std::move(children)) {}
    void add_child(NodePtr child) { children_.push_back(std::move(child)); }
    NodeStatus tick(Blackboard& blackboard) override;

private:
    std::vector<NodePtr> children_;
};

class Selector final : public BehaviorNode {
public:
    Selector() = default;
    explicit Selector(std::vector<NodePtr> children) : children_(std::move(children)) {}
    void add_child(NodePtr child) { children_.push_back(std::move(child)); }
    NodeStatus tick(Blackboard& blackboard) override;

private:
    std::vector<NodePtr> children_;
};

class Condition final : public BehaviorNode {
public:
    explicit Condition(std::function<bool(Blackboard&)> predicate)
        : predicate_(std::move(predicate)) {
        if (!predicate_) throw std::invalid_argument("condition predicate cannot be empty");
    }
    NodeStatus tick(Blackboard& blackboard) override;

private:
    std::function<bool(Blackboard&)> predicate_;
};

class Action final : public BehaviorNode {
public:
    explicit Action(std::function<NodeStatus(Blackboard&)> action)
        : action_(std::move(action)) {
        if (!action_) throw std::invalid_argument("action callback cannot be empty");
    }
    NodeStatus tick(Blackboard& blackboard) override { return action_(blackboard); }

private:
    std::function<NodeStatus(Blackboard&)> action_;
};

class Inverter final : public BehaviorNode {
public:
    explicit Inverter(NodePtr child) : child_(std::move(child)) {
        if (!child_) throw std::invalid_argument("inverter child cannot be null");
    }
    NodeStatus tick(Blackboard& blackboard) override;

private:
    NodePtr child_;
};

class BehaviorTree {
public:
    BehaviorTree() = default;
    explicit BehaviorTree(NodePtr root) : root_(std::move(root)) {
        if (!root_) throw std::invalid_argument("behavior tree root cannot be null");
    }
    void set_root(NodePtr root);
    NodeStatus tick(Blackboard& blackboard);
    bool has_root() const { return static_cast<bool>(root_); }

private:
    NodePtr root_;
};

} // namespace ai
} // namespace neon
