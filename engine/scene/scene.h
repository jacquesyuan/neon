// =============================================================================
// NEON Engine - scene and world management
// =============================================================================
#pragma once

#include "core/math/transform.h"
#include "ecs/world.h"
#include "serialization/json.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace neon {
namespace scene {

struct Name {
    std::string value;
};

class Scene {
public:
    explicit Scene(std::string name = "Scene") : name_(std::move(name)) {}

    const std::string& name() const { return name_; }
    void set_name(std::string name) { name_ = std::move(name); }

    ecs::Entity create_entity(const std::string& name = {});
    void destroy_entity(ecs::Entity entity) { world_.destroy_entity(entity); }
    usize entity_count() const { return world_.living_entity_count(); }

    ecs::World& world() { return world_; }
    const ecs::World& world() const { return world_; }
    void update(f32 dt) { world_.update(dt); }

    json::Value to_json() const;
    bool load_json(const json::Value& value, std::string* error = nullptr);
    bool save(const std::string& path, std::string* error = nullptr) const;
    bool load(const std::string& path, std::string* error = nullptr);

    bool validate(std::vector<std::string>* errors = nullptr) const;

private:
    std::string name_;
    ecs::World world_;
};

class SceneManager {
public:
    Scene& create(const std::string& name);
    Scene* get(const std::string& name);
    const Scene* get(const std::string& name) const;
    bool remove(const std::string& name);
    std::vector<std::string> names() const;
    usize count() const { return scenes_.size(); }

private:
    std::map<std::string, std::unique_ptr<Scene>> scenes_;
};

} // namespace scene
} // namespace neon
