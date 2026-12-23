#include "catch_amalgamated.hpp"

#include "ecs/world.h"

namespace {

struct Position {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Velocity {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

class MovementSystem final : public neon::ecs::System {
public:
    void update(neon::ecs::World& world, neon::f32 dt) override {
        world.view<Position, Velocity>([dt](neon::ecs::Entity, Position& p,
                                            const Velocity& v) {
            p.x += v.x * dt;
            p.y += v.y * dt;
            p.z += v.z * dt;
        });
    }

    const char* name() const override { return "movement"; }
};

} // namespace

TEST_CASE("ECS entities are generation checked and recycled", "[ecs]") {
    neon::ecs::World world;
    const auto first = world.create_entity();
    const auto second = world.create_entity();

    REQUIRE(first.valid());
    REQUIRE(first != second);
    REQUIRE(world.is_alive(first));
    REQUIRE(world.living_entity_count() == 2);

    world.destroy_entity(first);
    REQUIRE_FALSE(world.is_alive(first));
    REQUIRE(world.living_entity_count() == 1);

    const auto recycled = world.create_entity();
    REQUIRE(recycled.index() == first.index());
    REQUIRE(recycled != first);
    REQUIRE(world.is_alive(recycled));
    REQUIRE_FALSE(world.is_alive(first));
}

TEST_CASE("ECS sparse stores preserve components across removal", "[ecs]") {
    neon::ecs::World world;
    const auto a = world.create_entity();
    const auto b = world.create_entity();
    const auto c = world.create_entity();

    world.add_component<Position>(a, Position{1.0f, 2.0f, 3.0f});
    world.add_component<Position>(b, Position{4.0f, 5.0f, 6.0f});
    world.add_component<Position>(c, Position{7.0f, 8.0f, 9.0f});
    world.add_component<Velocity>(a, Velocity{2.0f, 0.0f, 0.0f});

    REQUIRE(world.count<Position>() == 3);
    REQUIRE(world.has_component<Velocity>(a));
    REQUIRE_FALSE(world.has_component<Velocity>(b));

    world.remove_component<Position>(b);
    REQUIRE_FALSE(world.has_component<Position>(b));
    REQUIRE(world.count<Position>() == 2);
    REQUIRE(world.get_component<Position>(a).x == 1.0f);
    REQUIRE(world.get_component<Position>(c).x == 7.0f);

    world.destroy_entity(a);
    REQUIRE(world.count<Position>() == 1);
    REQUIRE(world.count<Velocity>() == 0);
    REQUIRE(world.get_component<Position>(c).z == 9.0f);
}

TEST_CASE("ECS views and systems update real component data", "[ecs]") {
    neon::ecs::World world;
    const auto entity = world.create_entity();
    world.add_component<Position>(entity, Position{0.0f, 1.0f, 2.0f});
    world.add_component<Velocity>(entity, Velocity{2.0f, 4.0f, -2.0f});
    world.add_component<Position>(world.create_entity(), Position{10.0f, 0.0f, 0.0f});

    int moving = 0;
    world.view<Position, Velocity>([&](neon::ecs::Entity, Position&, const Velocity&) {
        ++moving;
    });
    REQUIRE(moving == 1);

    world.add_system(std::make_unique<MovementSystem>());
    world.update(0.5f);

    const auto& position = world.get_component<Position>(entity);
    REQUIRE(position.x == 1.0f);
    REQUIRE(position.y == 3.0f);
    REQUIRE(position.z == 1.0f);
}
