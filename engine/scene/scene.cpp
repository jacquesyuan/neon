#include "scene/scene.h"

#include "core/platform/fs.h"

#include <cmath>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace neon {
namespace scene {
namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

bool finite_vec(const math::Vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool finite_quat(const math::Quat& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) &&
           std::isfinite(value.w);
}

json::Value vec_json(const math::Vec3& value) {
    json::Value result(json::Type::Array);
    result.push_back(json::Value(static_cast<double>(value.x)));
    result.push_back(json::Value(static_cast<double>(value.y)));
    result.push_back(json::Value(static_cast<double>(value.z)));
    return result;
}

json::Value quat_json(const math::Quat& value) {
    json::Value result(json::Type::Array);
    result.push_back(json::Value(static_cast<double>(value.x)));
    result.push_back(json::Value(static_cast<double>(value.y)));
    result.push_back(json::Value(static_cast<double>(value.z)));
    result.push_back(json::Value(static_cast<double>(value.w)));
    return result;
}

bool vec_from_json(const json::Value& value, math::Vec3& result) {
    if (!value.is_array() || value.size() != 3) return false;
    math::Vec3 parsed;
    for (size_t i = 0; i < 3; ++i) {
        if (!value[i].is_number() || !std::isfinite(value[i].as_number())) return false;
        parsed[i] = static_cast<float>(value[i].as_number());
    }
    result = parsed;
    return true;
}

bool quat_from_json(const json::Value& value, math::Quat& result) {
    if (!value.is_array() || value.size() != 4) return false;
    math::Quat parsed;
    for (size_t i = 0; i < 4; ++i) {
        if (!value[i].is_number() || !std::isfinite(value[i].as_number())) return false;
        (&parsed.x)[i] = static_cast<float>(value[i].as_number());
    }
    result = parsed;
    return true;
}

json::Value transform_json(const math::Transform& transform) {
    json::Value result(json::Type::Object);
    result["position"] = vec_json(transform.position);
    result["rotation"] = quat_json(transform.rotation);
    result["scale"] = vec_json(transform.scale);
    return result;
}

bool transform_from_json(const json::Value& value, math::Transform& result) {
    if (!value.is_object()) return false;
    math::Transform parsed;
    if (!vec_from_json(value["position"], parsed.position) ||
        !quat_from_json(value["rotation"], parsed.rotation) ||
        !vec_from_json(value["scale"], parsed.scale))
        return false;
    result = parsed;
    return true;
}

} // namespace

ecs::Entity Scene::create_entity(const std::string& name) {
    const auto entity = world_.create_entity();
    world_.add_component<Name>(entity, Name{name});
    world_.add_component<math::Transform>(entity);
    return entity;
}

json::Value Scene::to_json() const {
    json::Value root(json::Type::Object);
    root["format"] = json::Value("neon.scene");
    root["version"] = json::Value(1);
    root["name"] = json::Value(name_);
    json::Value entities(json::Type::Array);
    for (const auto entity : world_.entities()) {
        json::Value item(json::Type::Object);
        item["handle"] = json::Value(std::to_string(entity.value));
        if (world_.has_component<Name>(entity))
            item["name"] = json::Value(world_.get_component<Name>(entity).value);
        if (world_.has_component<math::Transform>(entity))
            item["transform"] = transform_json(world_.get_component<math::Transform>(entity));
        entities.push_back(std::move(item));
    }
    root["entities"] = std::move(entities);
    return root;
}

bool Scene::load_json(const json::Value& value, std::string* error) {
    if (error) error->clear();
    if (!value.is_object()) return fail(error, "scene root must be an object");
    if (value["format"].as_string() != "neon.scene")
        return fail(error, "unsupported scene format");
    if (value["version"].as_int(-1) != 1) return fail(error, "unsupported scene version");
    const std::string new_name = value["name"].as_string();
    if (new_name.empty()) return fail(error, "scene name cannot be empty");
    const auto& entities = value["entities"];
    if (!entities.is_array()) return fail(error, "scene entities must be an array");

    struct Record {
        bool has_name = false;
        std::string name;
        bool has_transform = false;
        math::Transform transform;
    };
    std::vector<Record> records;
    std::unordered_set<std::string> names;
    for (size_t i = 0; i < entities.size(); ++i) {
        const auto& item = entities[i];
        if (!item.is_object()) return fail(error, "scene entity must be an object");
        Record record;
        if (item.contains("name")) {
            if (!item["name"].is_string()) return fail(error, "entity name must be a string");
            record.has_name = true;
            record.name = item["name"].as_string();
            if (record.name.empty()) return fail(error, "entity name cannot be empty");
            if (!names.insert(record.name).second)
                return fail(error, "duplicate entity name: " + record.name);
        }
        if (item.contains("transform")) {
            record.has_transform = true;
            if (!transform_from_json(item["transform"], record.transform))
                return fail(error, "invalid entity transform");
        }
        records.push_back(std::move(record));
    }

    world_.clear();
    name_ = new_name;
    for (const auto& record : records) {
        const auto entity = world_.create_entity();
        if (record.has_name) world_.add_component<Name>(entity, Name{record.name});
        if (record.has_transform)
            world_.add_component<math::Transform>(entity, record.transform);
    }
    return true;
}

bool Scene::save(const std::string& path, std::string* error) const {
    if (error) error->clear();
    if (!fs::write_file(path, json::stringify(to_json(), 2)))
        return fail(error, "could not write scene: " + path);
    return true;
}

bool Scene::load(const std::string& path, std::string* error) {
    if (error) error->clear();
    std::string contents;
    if (!fs::read_file(path, contents)) return fail(error, "could not read scene: " + path);
    std::string parse_error;
    const auto value = json::parse(contents, &parse_error);
    if (!parse_error.empty()) return fail(error, parse_error);
    return load_json(value, error);
}

bool Scene::validate(std::vector<std::string>* errors) const {
    std::vector<std::string> local;
    if (name_.empty()) local.push_back("scene name cannot be empty");
    std::unordered_set<std::string> names;
    for (const auto entity : world_.entities()) {
        if (!world_.has_component<Name>(entity) ||
            world_.get_component<Name>(entity).value.empty()) {
            local.push_back("entity " + std::to_string(entity.value) + " has no name");
        } else {
            const auto& name = world_.get_component<Name>(entity).value;
            if (!names.insert(name).second) local.push_back("duplicate entity name: " + name);
        }
        if (!world_.has_component<math::Transform>(entity)) {
            local.push_back("entity " + std::to_string(entity.value) + " has no transform");
        } else {
            const auto& transform = world_.get_component<math::Transform>(entity);
            if (!finite_vec(transform.position) || !finite_quat(transform.rotation) ||
                !finite_vec(transform.scale))
                local.push_back("entity " + std::to_string(entity.value) +
                                " has a non-finite transform");
        }
    }
    if (errors) *errors = std::move(local);
    return errors ? errors->empty() : local.empty();
}

Scene& SceneManager::create(const std::string& name) {
    if (name.empty()) throw std::invalid_argument("scene name cannot be empty");
    if (scenes_.find(name) != scenes_.end())
        throw std::invalid_argument("scene already exists: " + name);
    auto scene = std::make_unique<Scene>(name);
    auto& result = *scene;
    scenes_.emplace(name, std::move(scene));
    return result;
}

Scene* SceneManager::get(const std::string& name) {
    const auto it = scenes_.find(name);
    return it == scenes_.end() ? nullptr : it->second.get();
}

const Scene* SceneManager::get(const std::string& name) const {
    const auto it = scenes_.find(name);
    return it == scenes_.end() ? nullptr : it->second.get();
}

bool SceneManager::remove(const std::string& name) {
    return scenes_.erase(name) != 0;
}

std::vector<std::string> SceneManager::names() const {
    std::vector<std::string> result;
    result.reserve(scenes_.size());
    for (const auto& item : scenes_) result.push_back(item.first);
    return result;
}

} // namespace scene
} // namespace neon
