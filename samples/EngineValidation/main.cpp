// CPU-side engine validation sample. This is intentionally not a game or a
// rendering demo; it exercises the currently available CPU engine subsystems.
#include "ai/behavior_tree.h"
#include "ai/navigation.h"
#include "audio/audio_engine.h"
#include "core/math/transform.h"
#include "ecs/world.h"
#include "jobs/job_system.h"
#include "physics/physics_world.h"
#include "profiling/profiler.h"

#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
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

        neon::physics::PhysicsWorld physics;
        neon::physics::Plane ground;
        physics.add_plane(ground);
        neon::physics::SphereBody falling_body;
        falling_body.position = neon::math::Vec3(0.0f, 2.0f, 0.0f);
        falling_body.radius = 0.5f;
        falling_body.restitution = 0.0f;
        const auto falling_handle = physics.add_body(falling_body);
        {
            auto timer = profiler.scope("validation.physics_step");
            for (int step = 0; step < 120; ++step) physics.step(1.0f / 60.0f);
        }
        const auto* settled_body = physics.get_body(falling_handle);
        const bool physics_valid = settled_body && settled_body->position.y >= 0.4f &&
                                   std::isfinite(settled_body->position.y);

        neon::audio::AudioEngine audio(48000);
        neon::audio::SoundSource audio_source;
        audio_source.position = neon::math::Vec3(2.0f, 0.0f, 0.0f);
        audio_source.waveform = neon::audio::Waveform::Square;
        audio.add_source(audio_source);
        neon::audio::AudioBuffer audio_buffer;
        {
            auto timer = profiler.scope("validation.audio_mix");
            audio_buffer = audio.render(480);
        }
        const bool audio_valid = audio_buffer.peak > 0.0f && audio_buffer.rms > 0.0f &&
                                 audio_buffer.frames == 480;

        neon::ai::NavigationGrid navigation_grid;
        navigation_grid.resize(5, 5);
        for (neon::usize y = 0; y < 4; ++y)
            navigation_grid.set_cell(2, y, neon::ai::NavigationCell::Blocked);
        neon::ai::NavigationGridNavigator navigator(navigation_grid);
        neon::ai::NavigationPath navigation_path;
        int behavior_actions = 0;
        bool behavior_valid = false;
        {
            auto timer = profiler.scope("validation.ai_navigation");
            navigation_path = navigator.find_path(0, 0, 4, 0);
            neon::ai::Blackboard blackboard;
            blackboard.set("ready", true);
            std::vector<neon::ai::NodePtr> behavior_children;
            behavior_children.push_back(std::make_unique<neon::ai::Condition>(
                [](neon::ai::Blackboard& board) { return board.get_bool("ready"); }));
            behavior_children.push_back(std::make_unique<neon::ai::Action>(
                [&](neon::ai::Blackboard&) {
                    ++behavior_actions;
                    return neon::ai::NodeStatus::Success;
                }));
            neon::ai::BehaviorTree behavior_tree(
                std::make_unique<neon::ai::Sequence>(std::move(behavior_children)));
            behavior_valid = behavior_tree.tick(blackboard) == neon::ai::NodeStatus::Success;
        }
        const bool ai_valid = navigation_path.found && behavior_valid && behavior_actions == 1;

        float first_x = 0.0f;
        world.view<neon::math::Transform>([&](neon::ecs::Entity, neon::math::Transform& transform) {
            if (transform.position.x >= 0.0f && first_x == 0.0f) first_x = transform.position.x;
        });
        const bool valid = values.back() == 63 * 63 && std::isfinite(first_x) &&
                           physics_valid && audio_valid && ai_valid;
        std::cout << "NEON EngineValidation: CPU ECS + jobs + physics + audio + AI checks\n"
                  << "Entities: " << world.living_entity_count() << "\n"
                  << "Parallel checksum: " << values.back() << "\n"
                  << "Physics body Y: " << (settled_body ? settled_body->position.y : -1.0f) << "\n"
                  << "Physics contacts: " << physics.telemetry().contact_pairs << "\n"
                  << "Audio RMS / peak: " << audio_buffer.rms << " / " << audio_buffer.peak << "\n"
                  << "AI path points: " << navigation_path.points.size() << "\n"
                  << "Rendering/device audio backends: not configured; CPU audio and AI checks completed\n"
                  << "\n" << profiler.to_csv();
        return valid ? 0 : 1;
    } catch (const std::exception& exception) {
        std::cerr << "EngineValidation failed: " << exception.what() << '\n';
        return 1;
    }
}
