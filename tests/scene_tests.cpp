#include "catch_amalgamated.hpp"

#include "core/platform/fs.h"
#include "scene/scene.h"

#include <stdexcept>
#include <string>
#include <vector>

TEST_CASE("scene JSON and files round trip named transforms", "[scene]") {
    neon::scene::Scene scene("City");
    const auto first = scene.create_entity("player");
    scene.world().get_component<neon::math::Transform>(first).position =
        neon::math::Vec3(1.0f, 2.0f, 3.0f);
    scene.create_entity("camera");
    std::vector<std::string> errors;
    REQUIRE(scene.validate(&errors));
    REQUIRE(errors.empty());

    neon::scene::Scene loaded("Temporary");
    std::string error;
    REQUIRE(loaded.load_json(scene.to_json(), &error));
    REQUIRE(error.empty());
    REQUIRE(loaded.name() == "City");
    REQUIRE(loaded.entity_count() == 2);
    REQUIRE(loaded.validate());

    bool found_player = false;
    loaded.world().view<neon::scene::Name, neon::math::Transform>(
        [&](neon::ecs::Entity, const neon::scene::Name& name,
            const neon::math::Transform& transform) {
            if (name.value == "player") {
                found_player = true;
                REQUIRE(transform.position.x == 1.0f);
                REQUIRE(transform.position.y == 2.0f);
                REQUIRE(transform.position.z == 3.0f);
            }
        });
    REQUIRE(found_player);

    const std::string path = neon::fs::join(neon::fs::temp_dir(), "neon_scene_test.json");
    REQUIRE(scene.save(path, &error));
    neon::scene::Scene from_disk;
    REQUIRE(from_disk.load(path, &error));
    REQUIRE(from_disk.name() == "City");
    REQUIRE(from_disk.entity_count() == 2);
    REQUIRE(neon::fs::remove(path));
}

TEST_CASE("scene loading rejects invalid data without partial replacement", "[scene]") {
    neon::scene::Scene scene("Stable");
    scene.create_entity("one");
    auto invalid = scene.to_json();
    invalid["entities"][0]["transform"]["position"][0] = neon::json::Value("bad");

    std::string error;
    REQUIRE_FALSE(scene.load_json(invalid, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(scene.name() == "Stable");
    REQUIRE(scene.entity_count() == 1);

    invalid = scene.to_json();
    invalid["entities"][0]["name"] = neon::json::Value("one");
    const auto duplicate = invalid["entities"][0];
    invalid["entities"].push_back(duplicate);
    REQUIRE_FALSE(scene.load_json(invalid, &error));
    REQUIRE(scene.entity_count() == 1);
}

TEST_CASE("scene manager and world reset preserve handle safety", "[scene]") {
    neon::scene::SceneManager manager;
    auto& scene = manager.create("World");
    scene.create_entity("entity");
    REQUIRE(manager.get("World") == &scene);
    REQUIRE(manager.names().size() == 1);
    REQUIRE_THROWS_AS(manager.create("World"), std::invalid_argument);

    const auto stale = scene.world().create_entity();
    scene.world().clear();
    REQUIRE_FALSE(scene.world().is_alive(stale));
    const auto replacement = scene.world().create_entity();
    REQUIRE(replacement != stale);
    REQUIRE(scene.world().is_alive(replacement));

    REQUIRE(manager.remove("World"));
    REQUIRE(manager.count() == 0);
}
