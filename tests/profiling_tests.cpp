#include "catch_amalgamated.hpp"

#include "profiling/profiler.h"
#include "serialization/json.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>

TEST_CASE("profiler records scoped samples and exports telemetry", "[profiling]") {
    neon::profiling::Profiler profiler;
    {
        auto timer = profiler.scope("update");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    profiler.record("manual", 1000000);

    const auto samples = profiler.snapshot();
    REQUIRE(samples.size() == 2);
    const auto update = std::find_if(samples.begin(), samples.end(), [](const auto& sample) {
        return sample.name == "update";
    });
    REQUIRE(update != samples.end());
    REQUIRE(update->count == 1);
    REQUIRE(update->total_ns > 0);

    std::string error;
    const auto report = neon::json::parse(profiler.to_json(), &error);
    REQUIRE(error.empty());
    REQUIRE(report.is_object());
    REQUIRE(report["process"]["logical_cores"].as_int() > 0);
    REQUIRE(report["cpu_samples"].size() == 2);
    REQUIRE(report["gpu_status"].as_string().find("unavailable") != std::string::npos);
    REQUIRE(profiler.to_csv().find("name,count,total_ms") == 0);
}

TEST_CASE("process snapshot contains measured host values", "[profiling]") {
    const auto snapshot = neon::profiling::capture_process_snapshot();
    REQUIRE(snapshot.pid > 0);
    REQUIRE(snapshot.logical_cores > 0);
    REQUIRE(snapshot.total_memory_bytes > 0);
    REQUIRE(snapshot.timestamp_ns > 0);
}
