// CPU-side engine validation sample. This is intentionally not a game or a
// rendering demo; it exercises the currently available ECS and job systems.
#include "core/math/transform.h"
#include "ecs/world.h"
#include "jobs/job_system.h"
#include "profiling/profiler.h"

#include <cmath>
#include <exception>
#include <iostream>
#include <vector>

namespace {

struct Velocity {
    neon::math::Vec3 value{1.0f, 0.0f, 0.0f};
};

class MovementSystem final : public neon::ecs::System {
public:
    void update(neon::ecs::World& world, neon::f32 dt) override {
        world.view<neon::math::Transform, Velocity>(
            [dt](neon::ecs::Entity, neon::math::Transform& transform, const Velocity& velocity) {
                transform.position = transform.position + velocity.value * dt;
            });
    }
};

} // namespace

int main() {
    try {
        neon::profiling::Profiler profiler;
        neon::ecs::World world;
        for (neon::u32 i = 0; i < 32; ++i) {
            const auto entity = world.create_entity();
            world.add_component<neon::math::Transform>(
                entity, neon::math::Transform(neon::math::Vec3(static_cast<float>(i), 0.0f, 0.0f)));
            world.add_component<Velocity>(entity);
        }
        world.add_system(std::make_unique<MovementSystem>());
        {
            auto timer = profiler.scope("validation.ecs_update");
            for (int step = 0; step < 60; ++step) world.update(1.0f / 60.0f);
        }

        std::vector<neon::u64> values(64, 0);
        {
            neon::jobs::JobSystem pool(0);
            auto timer = profiler.scope("validation.job_parallel_for");
            pool.parallel_for(values.size(), [&](neon::usize i) { values[i] = i * i; });
        }

        float first_x = 0.0f;
        world.view<neon::math::Transform>([&](neon::ecs::Entity, neon::math::Transform& transform) {
            if (transform.position.x >= 0.0f && first_x == 0.0f) first_x = transform.position.x;
        });
        const bool valid = values.back() == 63 * 63 && std::isfinite(first_x);
        std::cout << "NEON EngineValidation: CPU ECS + job-system checks\n"
                  << "Entities: " << world.living_entity_count() << "\n"
                  << "Parallel checksum: " << values.back() << "\n"
                  << "Rendering/physics/audio backends: not configured in this sample\n"
                  << "\n" << profiler.to_csv();
        return valid ? 0 : 1;
    } catch (const std::exception& exception) {
        std::cerr << "EngineValidation failed: " << exception.what() << '\n';
        return 1;
    }
}
