#include "cli.h"

#include "core/log.h"
#include "core/math/transform.h"
#include "core/platform/fs.h"
#include "core/platform/process.h"
#include "ecs/world.h"
#include "jobs/job_system.h"
#include "memory/allocator.h"
#include "physics/physics_world.h"
#include "profiling/profiler.h"
#include "serialization/json.h"
#include "scene/scene.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

#ifndef NEON_ENGINE_VERSION
#define NEON_ENGINE_VERSION "0.1.0"
#endif
#ifndef NEON_CMAKE_VERSION
#define NEON_CMAKE_VERSION "unknown"
#endif

namespace neon::cli {
namespace {

std::string compiler_id() {
#if defined(__clang__)
    return "clang";
#elif defined(__GNUC__)
    return "gcc";
#elif defined(_MSC_VER)
    return "msvc";
#else
    return "unknown";
#endif
}

std::string compiler_version() {
#if defined(__clang_version__)
    return __clang_version__;
#elif defined(__GNUC__)
    return __VERSION__;
#elif defined(_MSC_VER)
    return std::to_string(_MSC_VER);
#else
    return "unknown";
#endif
}

std::string operating_system() {
#if defined(_WIN32)
    return "Windows";
#elif defined(__linux__)
    return "Linux";
#elif defined(__APPLE__)
    return "macOS";
#else
    return "unknown";
#endif
}

void print_help() {
    std::cout << "NEON Engine " << NEON_ENGINE_VERSION << "\n"
              << "Usage: neon <command> [options]\n\n"
              << "Commands:\n"
              << "  --version, -v             Print engine version\n"
              << "  doctor [--json]           Inspect toolchain and host\n"
              << "  profile --cpu [--json|--csv]  Run a measured CPU profile\n"
              << "  physics profile [--json]  Run a measured physics simulation\n"
              << "  scene create <name> [path]  Create a JSON scene\n"
              << "  scene validate [path]       Validate a JSON scene\n"
              << "  test [--all]              Run the complete Catch2 suite\n"
              << "  -h, --help                Show this help\n";
}

int option_error(const std::string& message) {
    std::cerr << "neon: " << message << "\n";
    return 2;
}

int doctor(const std::vector<std::string>& args) {
    const bool json_output = args.size() == 2 && args[1] == "--json";
    if (args.size() > 2 || (args.size() == 2 && !json_output))
        return option_error("usage: neon doctor [--json]");

    const auto process = profiling::capture_process_snapshot();
    const auto memory = memory::global_memory_stats().snapshot();
    if (json_output) {
        json::Value root(json::Type::Object);
        root["engine_version"] = json::Value(NEON_ENGINE_VERSION);
        root["compiler"] = json::Value(compiler_id() + " " + compiler_version());
        root["cmake"] = json::Value(NEON_CMAKE_VERSION);
        root["os"] = json::Value(operating_system());
        root["cpu_cores"] = json::Value(static_cast<double>(process.logical_cores));
        root["cpu_load"] = json::Value(process.cpu_load);
        root["process_memory_bytes"] = json::Value(static_cast<double>(process.process_memory_bytes));
        root["total_memory_bytes"] = json::Value(static_cast<double>(process.total_memory_bytes));
        root["working_directory"] = json::Value(fs::cwd());
        root["log_level"] = json::Value(to_string(Logger::instance().level()));
        root["tracked_memory_bytes"] = json::Value(static_cast<double>(memory.current_bytes));
        root["gpu_status"] = json::Value("unavailable: no rendering backend is configured");
        std::cout << json::stringify(root, 2) << '\n';
        return 0;
    }

    std::cout << "NEON doctor\n"
              << "  Engine        : " << NEON_ENGINE_VERSION << "\n"
              << "  Compiler      : " << compiler_id() << " " << compiler_version() << "\n"
              << "  CMake         : " << NEON_CMAKE_VERSION << "\n"
              << "  OS            : " << operating_system() << "\n"
              << "  CPU cores     : " << process.logical_cores << "\n"
              << "  CPU load      : " << process.cpu_load << "\n"
              << "  Process RSS   : " << process.process_memory_bytes << " bytes\n"
              << "  Total memory  : " << process.total_memory_bytes << " bytes\n"
              << "  Working dir   : " << fs::cwd() << "\n"
              << "  Log level     : " << to_string(Logger::instance().level()) << "\n"
              << "  Tracked memory: " << memory.current_bytes << " bytes\n"
              << "  GPU           : unavailable (no rendering backend configured)\n";
    return 0;
}

void print_profile_text(const profiling::Profiler& profiler) {
    std::cout << "CPU profile (measured in this process)\n"
              << std::left << std::setw(28) << "name" << std::right
              << std::setw(8) << "count" << std::setw(14) << "total ms"
              << std::setw(14) << "average ms" << std::setw(12) << "min ms"
              << std::setw(12) << "max ms" << '\n';
    for (const auto& sample : profiler.snapshot()) {
        std::cout << std::left << std::setw(28) << sample.name << std::right
                  << std::setw(8) << sample.count << std::fixed << std::setprecision(3)
                  << std::setw(14) << sample.total_ms() << std::setw(14)
                  << sample.average_ms() << std::setw(12) << sample.min_ms()
                  << std::setw(12) << sample.max_ms() << '\n';
    }
    std::cout << "GPU profile  : unavailable (no rendering backend configured)\n";
}

int profile(const std::vector<std::string>& args) {
    if (args.size() < 2 || args[1] != "--cpu")
        return option_error("usage: neon profile --cpu [--json|--csv]");
    bool json_output = false;
    bool csv_output = false;
    for (size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--json") json_output = true;
        else if (args[i] == "--csv") csv_output = true;
        else return option_error("unknown profile option '" + args[i] + "'");
    }
    if (json_output && csv_output) return option_error("choose only one of --json or --csv");

    try {
        profiling::Profiler profiler;
        std::vector<u64> output(4096, 0);
        {
            jobs::JobSystem pool(0);
            auto timer = profiler.scope("jobs.parallel_for");
            pool.parallel_for(output.size(), [&](usize index) { output[index] = index * index; });
        }
        const usize last = output.size() - 1;
        if (output.back() != static_cast<u64>(last * last))
            return option_error("CPU profile self-check failed");

        float checksum = 0.0f;
        {
            ecs::World world;
            for (u32 i = 0; i < 256; ++i) {
                const auto entity = world.create_entity();
                world.add_component<math::Transform>(
                    entity, math::Transform(math::Vec3(static_cast<float>(i), 1.0f, 2.0f)));
            }
            auto timer = profiler.scope("ecs.transform_view");
            world.view<math::Transform>([&](ecs::Entity, math::Transform& transform) {
                checksum += transform.position.x;
            });
        }
        if (checksum <= 0.0f) return option_error("CPU profile self-check failed");

        if (json_output) std::cout << profiler.to_json() << '\n';
        else if (csv_output) std::cout << profiler.to_csv();
        else print_profile_text(profiler);
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "neon: profile failed: " << exception.what() << '\n';
        return 1;
    }
}

int scene_command(const std::vector<std::string>& args) {
    if (args.size() < 2)
        return option_error("usage: neon scene create <name> [path] | neon scene validate [path]");

    if (args[1] == "create") {
        bool json_output = false;
        bool force = false;
        std::vector<std::string> positional;
        for (size_t i = 2; i < args.size(); ++i) {
            if (args[i] == "--json") json_output = true;
            else if (args[i] == "--force") force = true;
            else if (!args[i].empty() && args[i][0] == '-')
                return option_error("unknown scene create option '" + args[i] + "'");
            else positional.push_back(args[i]);
        }
        if (positional.empty() || positional.size() > 2)
            return option_error("usage: neon scene create <name> [path] [--force] [--json]");
        const std::string& name = positional[0];
        const std::string path = positional.size() == 2 ? positional[1] : name + ".scene.json";
        if (fs::exists(path) && !force)
            return option_error("scene file already exists (use --force): " + path);

        scene::Scene scene_value(name);
        scene_value.create_entity("root");
        std::string error;
        if (!scene_value.save(path, &error)) {
            std::cerr << "neon: " << error << '\n';
            return 1;
        }
        if (json_output) {
            json::Value root(json::Type::Object);
            root["path"] = json::Value(path);
            root["name"] = json::Value(name);
            root["entities"] = json::Value(static_cast<double>(scene_value.entity_count()));
            root["created"] = json::Value(true);
            std::cout << json::stringify(root, 2) << '\n';
        } else {
            std::cout << "Created scene '" << name << "' at " << path << " ("
                      << scene_value.entity_count() << " entity)\n";
        }
        return 0;
    }

    if (args[1] == "validate") {
        bool json_output = false;
        std::vector<std::string> positional;
        for (size_t i = 2; i < args.size(); ++i) {
            if (args[i] == "--json") json_output = true;
            else if (!args[i].empty() && args[i][0] == '-')
                return option_error("unknown scene validate option '" + args[i] + "'");
            else positional.push_back(args[i]);
        }
        if (positional.size() > 1)
            return option_error("usage: neon scene validate [path] [--json]");
        const std::string path = positional.empty() ? "scene.json" : positional[0];
        scene::Scene scene_value;
        std::string error;
        if (!scene_value.load(path, &error)) {
            if (json_output) {
                json::Value root(json::Type::Object);
                root["path"] = json::Value(path);
                root["valid"] = json::Value(false);
                root["error"] = json::Value(error);
                std::cout << json::stringify(root, 2) << '\n';
            } else {
                std::cerr << "neon: " << error << '\n';
            }
            return 1;
        }
        std::vector<std::string> errors;
        const bool valid = scene_value.validate(&errors);
        if (json_output) {
            json::Value root(json::Type::Object);
            root["path"] = json::Value(path);
            root["name"] = json::Value(scene_value.name());
            root["entities"] = json::Value(static_cast<double>(scene_value.entity_count()));
            root["valid"] = json::Value(valid);
            json::Value error_array(json::Type::Array);
            for (const auto& message : errors) error_array.push_back(json::Value(message));
            root["errors"] = std::move(error_array);
            std::cout << json::stringify(root, 2) << '\n';
        } else if (valid) {
            std::cout << "Scene '" << scene_value.name() << "' is valid ("
                      << scene_value.entity_count() << " entities)\n";
        } else {
            for (const auto& message : errors) std::cerr << "neon: " << message << '\n';
        }
        return valid ? 0 : 1;
    }

    return option_error("unknown scene command '" + args[1] + "'");
}

int physics_profile(const std::vector<std::string>& args) {
    if (args.size() < 2 || args[1] != "profile")
        return option_error("usage: neon physics profile [--json]");
    bool json_output = false;
    for (size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--json") json_output = true;
        else return option_error("unknown physics profile option '" + args[i] + "'");
    }

    try {
        profiling::Profiler profiler;
        physics::PhysicsWorld world(8);
        physics::Plane ground;
        world.add_plane(ground);
        std::vector<physics::BodyHandle> bodies;
        for (u32 i = 0; i < 64; ++i) {
            physics::SphereBody body;
            body.radius = 0.4f;
            body.position = math::Vec3(static_cast<float>(i % 8) * 1.1f,
                                       2.0f + static_cast<float>(i / 8) * 1.2f, 0.0f);
            body.restitution = 0.1f;
            bodies.push_back(world.add_body(body));
        }
        {
            auto timer = profiler.scope("physics.simulation");
            for (int step = 0; step < 120; ++step) world.step(1.0f / 60.0f);
        }
        for (const auto& handle : bodies) {
            const auto* body = world.get_body(handle);
            if (!body || !std::isfinite(body->position.x) ||
                !std::isfinite(body->position.y) || !std::isfinite(body->position.z))
                return option_error("physics simulation produced an invalid body");
        }

        if (json_output) {
            json::Value root(json::Type::Object);
            root["steps"] = json::Value(120);
            root["bodies"] = json::Value(static_cast<double>(bodies.size()));
            root["telemetry"] = json::parse(world.telemetry().to_json());
            root["profile"] = json::parse(profiler.to_json());
            std::cout << json::stringify(root, 2) << '\n';
        } else {
            const auto& telemetry = world.telemetry();
            std::cout << "Physics profile (64 spheres, 120 steps)\n"
                      << "  Frame time       : " << telemetry.frame_time_ms << " ms (last step)\n"
                      << "  Active bodies    : " << telemetry.active_bodies << "\n"
                      << "  Contact pairs    : " << telemetry.contact_pairs << "\n"
                      << "  Broadphase tests : " << telemetry.broadphase_tests << "\n"
                      << "  Narrowphase tests: " << telemetry.narrowphase_tests << "\n"
                      << "  Solver passes    : " << telemetry.solver_iterations << "\n"
                      << "  CCD checks/hits  : " << telemetry.ccd_checks << "/"
                      << telemetry.ccd_hits << "\n"
                      << "  Max penetration  : " << telemetry.max_penetration << "\n\n";
            print_profile_text(profiler);
        }
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "neon: physics profile failed: " << exception.what() << '\n';
        return 1;
    }
}

std::string shell_quote(const std::string& value) {
#ifdef _WIN32
    std::string result = "\"";
    for (char c : value) {
        if (c == '"' || c == '\\') result += '\\';
        result += c;
    }
    result += '"';
    return result;
#else
    std::string result = "'";
    for (char c : value) {
        if (c == '\'') result += "'\\''";
        else result += c;
    }
    result += '\'';
    return result;
#endif
}

int test_command(const std::vector<std::string>& args) {
    for (size_t i = 1; i < args.size(); ++i) {
        if (args[i] != "--all") return option_error("usage: neon test [--all]");
    }
#ifdef _WIN32
    const std::string executable = fs::join(fs::exe_dir(), "neon_tests.exe");
#else
    const std::string executable = fs::join(fs::exe_dir(), "neon_tests");
#endif
    if (!fs::is_file(executable)) {
        std::cerr << "neon: test runner not found at " << executable
                  << "; build with NEON_BUILD_TESTS=ON\n";
        return 2;
    }
    const std::string command = shell_quote(executable) + " --reporter compact";
    const int status = std::system(command.c_str());
    if (status == -1) {
        std::cerr << "neon: could not start test runner\n";
        return 1;
    }
    if (status == 0) return 0;
#ifdef _WIN32
    return status;
#else
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 1;
#endif
}

} // namespace

int run(const std::vector<std::string>& args) {
    if (args.empty() || args[0] == "--help" || args[0] == "-h") {
        print_help();
        return 0;
    }
    const std::string& command = args[0];
    if (command == "--version" || command == "-v") {
        if (args.size() != 1) return option_error("usage: neon --version");
        std::cout << "NEON Engine " << NEON_ENGINE_VERSION << '\n';
        return 0;
    }
    if (command == "doctor") return doctor(args);
    if (command == "profile") return profile(args);
    if (command == "physics") return physics_profile(args);
    if (command == "scene") return scene_command(args);
    if (command == "test") return test_command(args);

    std::cerr << "neon: unknown command '" << command << "'\n";
    return 1;
}

} // namespace neon::cli
