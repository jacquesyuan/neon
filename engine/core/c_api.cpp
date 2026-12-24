// =============================================================================
// NEON Engine - C ABI implementation. Bridges the stable C surface onto the
// C++20 compute subsystem.
// =============================================================================
#include "core/c_api.h"

#include "compute/compute.h"
#include "core/types.h"

#include <cstdio>
#include <cstring>
#include <string>

#ifndef NEON_ENGINE_VERSION
#define NEON_ENGINE_VERSION "0.1.0"
#endif

using neon::compute::ComputeSettings;
using neon::compute::HybridScheduler;

const char* neon_engine_version(void) { return NEON_ENGINE_VERSION; }

int neon_compute_device_count(int* gpu_out) {
    const auto devices = neon::compute::probe_devices();
    if (gpu_out) {
        *gpu_out = static_cast<int>(neon::compute::gpu_device_count(devices));
    }
    return static_cast<int>(devices.size());
}

int neon_compute_profile_json(int tiles, int iterations, char* out, int out_size) {
    ComputeSettings settings;
    settings.tile_count = static_cast<neon::u32>(tiles > 0 ? tiles : 1);
    settings.kernel_iterations = static_cast<neon::u32>(iterations > 0 ? iterations : 1);
    settings.mode = neon::compute::DispatchMode::Auto;

    HybridScheduler scheduler(settings);
    const neon::compute::ComputeTelemetry telemetry = scheduler.run_builtin_profile();
    const std::string json = telemetry.to_json_string();

    const int needed = static_cast<int>(json.size()) + 1;
    if (!out || out_size <= 0 || needed > out_size) return -needed;
    std::memcpy(out, json.c_str(), static_cast<neon::usize>(needed));
    return 0;
}

void neon_free_string(char* str) {
    std::free(reinterpret_cast<void*>(str));
}
