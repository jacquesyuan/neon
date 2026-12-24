// =============================================================================
// NEON Engine - hybrid CPU/GPU compute implementation.
// =============================================================================
#include "compute/compute.h"

#include "core/log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <thread>

#if defined(__linux__)
#include <dirent.h>
#endif

namespace neon {
namespace compute {

namespace {

constexpr f64 kInv32 = 1.0 / 4294967296.0; // 2^-32

// Deterministic 32-bit integer hash (xorshift-style). Same input bits always
// produce the same output bits on every device, which is what makes the
// built-in kernel safe to split across backends.
u32 hash_u32(u32 x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// Value noise in [0,1) from the hash; three FBM octaves per sample.
f64 noise_1d_f64(u32 seed, f64 x) {
    const u32 i = hash_u32(seed ^ static_cast<u32>(static_cast<u64>(x * 4096.0) & 0xffffffffu));
    return static_cast<f64>(i) * kInv32;
}

f64 fbm_sample(u32 seed, f64 x) {
    f64 sum = 0.0;
    f64 amplitude = 0.5;
    f64 frequency = 1.0;
    for (int octave = 0; octave < 3; ++octave) {
        sum += amplitude * noise_1d_f64(seed + static_cast<u32>(octave * 7919u), x * frequency);
        amplitude *= 0.5;
        frequency *= 2.0;
    }
    return sum;
}

double steady_ms_since(std::chrono::steady_clock::time_point start) {
    const auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(now - start).count();
}

} // namespace

// ---- Devices --------------------------------------------------------------------

std::vector<DeviceInfo> probe_devices() {
    std::vector<DeviceInfo> devices;

    DeviceInfo cpu;
    cpu.type = DeviceType::Cpu;
    cpu.name = "cpu-workers";
    cpu.backend_ready = true; // the job-system CPU backend is always compiled in
    cpu.units = std::max<u32>(1u, static_cast<u32>(std::thread::hardware_concurrency()));
    cpu.detail = "std::thread::hardware_concurrency";
    devices.push_back(std::move(cpu));

#if defined(__linux__)
    // Real enumeration of DRM render nodes and Vulkan ICD driver files. A
    // detected device means "hardware is visible", not "compute backend is
    // loaded"; backend_ready stays false until a backend is registered.
    u32 drm_nodes = 0;
    if (DIR* dir = opendir("/sys/class/drm")) {
        while (dirent* entry = readdir(dir)) {
            const std::string name = entry->d_name;
            if (name.rfind("renderD", 0) == 0) ++drm_nodes;
        }
        closedir(dir);
    }
    u32 icd_drivers = 0;
    if (DIR* dir = opendir("/usr/share/vulkan/icd.d")) {
        while (dirent* entry = readdir(dir)) {
            const std::string name = entry->d_name;
            if (name.size() > 5 && name.compare(name.size() - 5, 5, ".json") == 0) ++icd_drivers;
        }
        closedir(dir);
    }
    if (drm_nodes > 0) {
        DeviceInfo gpu;
        gpu.type = DeviceType::Gpu;
        gpu.name = "gpu-" + std::to_string(drm_nodes) + "-nodes";
        gpu.units = drm_nodes;
        gpu.backend_ready = false;
        gpu.detail = "/sys/class/drm render nodes; no compute backend registered";
        devices.push_back(std::move(gpu));
    } else if (icd_drivers > 0) {
        DeviceInfo gpu;
        gpu.type = DeviceType::Gpu;
        gpu.name = "gpu-icd-drivers";
        gpu.units = icd_drivers;
        gpu.backend_ready = false;
        gpu.detail = "Vulkan ICD JSONs present; no compute backend registered";
        devices.push_back(std::move(gpu));
    }
#endif

    return devices;
}

usize cpu_device_count(const std::vector<DeviceInfo>& devices) {
    usize count = 0;
    for (const auto& device : devices) {
        if (device.type == DeviceType::Cpu) ++count;
    }
    return count;
}

usize gpu_device_count(const std::vector<DeviceInfo>& devices) {
    usize count = 0;
    for (const auto& device : devices) {
        if (device.type == DeviceType::Gpu) ++count;
    }
    return count;
}

// ---- Settings ---------------------------------------------------------------------

const char* dispatch_mode_name(DispatchMode mode) {
    switch (mode) {
    case DispatchMode::Auto: return "auto";
    case DispatchMode::CpuOnly: return "cpu-only";
    case DispatchMode::GpuOffload: return "gpu-offload";
    }
    return "auto";
}

bool dispatch_mode_from_name(const std::string& name, DispatchMode& out_mode) {
    if (name == "auto") { out_mode = DispatchMode::Auto; return true; }
    if (name == "cpu-only") { out_mode = DispatchMode::CpuOnly; return true; }
    if (name == "gpu-offload") { out_mode = DispatchMode::GpuOffload; return true; }
    return false;
}

json::Value ComputeSettings::to_json() const {
    json::Value root(json::Type::Object);
    root["mode"] = json::Value(dispatch_mode_name(mode));
    root["gpu_tile_fraction"] = json::Value(static_cast<double>(gpu_tile_fraction));
    root["tile_count"] = json::Value(static_cast<double>(tile_count));
    root["kernel_iterations"] = json::Value(static_cast<double>(kernel_iterations));
    root["cpu_threads"] = json::Value(static_cast<double>(cpu_threads));
    return root;
}

ComputeSettings ComputeSettings::from_json(const json::Value& value, std::string* error) {
    ComputeSettings settings;
    if (!value.is_object()) {
        if (error) *error = "compute settings must be a JSON object";
        return settings;
    }
    const std::string mode = value["mode"].as_string("auto");
    if (!dispatch_mode_from_name(mode, settings.mode)) {
        if (error) *error = "unknown compute mode '" + mode + "'";
        return settings;
    }
    settings.gpu_tile_fraction = static_cast<f32>(
        std::clamp(value["gpu_tile_fraction"].as_number(0.25), 0.0, 1.0));
    settings.tile_count = static_cast<u32>(
        std::clamp(value["tile_count"].as_int(128), 1, 1000000));
    settings.kernel_iterations = static_cast<u32>(
        std::clamp(value["kernel_iterations"].as_int(512), 1, 1000000));
    settings.cpu_threads = static_cast<u32>(
        std::clamp(value["cpu_threads"].as_int(0), 0, 256));
    return settings;
}

// ---- Backends -----------------------------------------------------------------------

void CpuBackend::execute(u32 begin, u32 end, const std::function<void(u32)>& fn) {
    if (end <= begin) return;
    jobs_.parallel_for(static_cast<usize>(end - begin), [&](usize index) {
        fn(begin + static_cast<u32>(index));
    });
}

// ---- Built-in kernel ------------------------------------------------------------------

TileResult environment_noise_kernel(u32 tile_index, u32 tile_count, u32 iterations) {
    if (tile_count == 0) return TileResult{};
    const u32 seed = hash_u32(tile_index * 2654435761u + 1u);
    f64 sum = 0.0;
    for (u32 k = 0; k < iterations; ++k) {
        const f64 x = static_cast<f64>(k) * 0.6180339887498949 +
                      static_cast<f64>(tile_index) * 0.3819660112501051;
        sum += fbm_sample(seed, x);
    }
    TileResult result;
    result.value = sum / static_cast<f64>(std::max<u32>(1u, iterations));
    return result;
}

// ---- Telemetry ------------------------------------------------------------------------

json::Value ComputeTelemetry::to_json() const {
    json::Value root(json::Type::Object);
    root["mode"] = json::Value(mode);
    root["tiles_total"] = json::Value(static_cast<double>(tiles_total));
    root["gpu_tiles"] = json::Value(static_cast<double>(gpu_tiles));
    root["cpu_tiles"] = json::Value(static_cast<double>(cpu_tiles));
    root["fallback_tiles"] = json::Value(static_cast<double>(fallback_tiles));
    root["checksum"] = json::Value(checksum);
    root["min_value"] = json::Value(min_value);
    root["max_value"] = json::Value(max_value);
    root["total_time_ms"] = json::Value(total_time_ms);
    root["gpu_backend_used"] = json::Value(gpu_backend_used);
    root["gpu_backend_status"] = json::Value(gpu_backend_status);
    json::Value device_array(json::Type::Array);
    for (const auto& device : devices) {
        json::Value entry(json::Type::Object);
        entry["backend"] = json::Value(device.backend_name);
        entry["device_type"] = json::Value(device.type == DeviceType::Gpu ? "gpu" : "cpu");
        entry["tiles"] = json::Value(static_cast<double>(device.tiles_executed));
        entry["time_ms"] = json::Value(device.execute_time_ms);
        device_array.push_back(std::move(entry));
    }
    root["devices"] = device_array;
    return root;
}

std::string ComputeTelemetry::to_json_string() const { return json::stringify(to_json(), 2); }

// ---- Hybrid scheduler -------------------------------------------------------------------

HybridScheduler::HybridScheduler(const ComputeSettings& settings)
    : settings_(settings), jobs_(nullptr), owns_jobs_(true) {
    jobs_ = new jobs::JobSystem(settings.cpu_threads);
}

HybridScheduler::~HybridScheduler() {
    if (owns_jobs_ && jobs_) {
        delete jobs_;
        jobs_ = nullptr;
    }
}

void HybridScheduler::set_settings(const ComputeSettings& settings) { settings_ = settings; }

void HybridScheduler::set_gpu_backend(std::shared_ptr<IComputeBackend> backend) {
    gpu_backend_ = std::move(backend);
}

u32 HybridScheduler::gpu_tile_budget(u32 tiles) const {
    if (tiles == 0) return 0;
    if (settings_.mode == DispatchMode::CpuOnly) return 0;
    if (!gpu_backend_ || !gpu_backend_->available()) return 0;
    if (settings_.mode == DispatchMode::GpuOffload) return tiles;
    const f32 fraction = std::clamp(settings_.gpu_tile_fraction, 0.0f, 1.0f);
    return static_cast<u32>(std::floor(static_cast<f64>(tiles) * fraction));
}

ComputeTelemetry HybridScheduler::run(const TileKernel& kernel) {
    ComputeTelemetry telemetry;
    telemetry.mode = dispatch_mode_name(settings_.mode);
    const u32 tiles = std::max<u32>(1u, settings_.tile_count);
    const u32 iterations = std::max<u32>(1u, settings_.kernel_iterations);
    telemetry.tiles_total = tiles;

    std::vector<TileResult> results(tiles);

    const auto total_start = std::chrono::steady_clock::now();

    const u32 budget = gpu_tile_budget(tiles);
    u32 gpu_tiles_done = 0;
    u32 fallback_tiles = 0;
    double fallback_ms = 0.0;
    if (budget > 0 && gpu_backend_) {
        const auto gpu_start = std::chrono::steady_clock::now();
        bool gpu_ok = true;
        try {
            gpu_backend_->execute(0u, budget, [&](u32 tile) {
                results[tile] = kernel(tile, tiles, iterations);
            });
            gpu_tiles_done = budget;
        } catch (const std::exception& ex) {
            gpu_ok = false;
            Logger::instance().log(LogLevel::Warn, __FILE__, __LINE__,
                                   std::string("compute: GPU backend '") + gpu_backend_->name() +
                                       "' failed (" + ex.what() + "); tiles re-dispatched to CPU");
        } catch (...) {
            gpu_ok = false;
            Logger::instance().log(LogLevel::Warn, __FILE__, __LINE__,
                                   std::string("compute: GPU backend '") + gpu_backend_->name() +
                                       "' failed; tiles re-dispatched to CPU");
        }
        const double gpu_ms = steady_ms_since(gpu_start);
        if (!gpu_ok) {
            // Kernels are pure: re-running the whole range on CPU is safe and
            // deterministic even after a partial backend failure.
            fallback_tiles = budget;
            const auto fallback_start = std::chrono::steady_clock::now();
            CpuBackend cpu(*jobs_);
            cpu.execute(0u, budget, [&](u32 tile) {
                results[tile] = kernel(tile, tiles, iterations);
            });
            fallback_ms = steady_ms_since(fallback_start);
        }
        if (gpu_tiles_done > 0) {
            DeviceTelemetry gpu_entry;
            gpu_entry.backend_name = gpu_backend_->name();
            gpu_entry.type = DeviceType::Gpu;
            gpu_entry.tiles_executed = gpu_tiles_done;
            gpu_entry.execute_time_ms = gpu_ms;
            telemetry.devices.push_back(std::move(gpu_entry));
        }
    }
    telemetry.gpu_tiles = gpu_tiles_done;
    telemetry.fallback_tiles = fallback_tiles;
    telemetry.gpu_backend_used = gpu_tiles_done > 0;

    // The CPU executes the non-GPU range plus any fallback tiles.
    const u32 cpu_begin = budget;
    const u32 cpu_tiles = tiles - gpu_tiles_done;
    if (cpu_tiles > 0) {
        const auto cpu_start = std::chrono::steady_clock::now();
        CpuBackend cpu(*jobs_);
        cpu.execute(cpu_begin, tiles, [&](u32 tile) {
            results[tile] = kernel(tile, tiles, iterations);
        });
        DeviceTelemetry cpu_entry;
        cpu_entry.backend_name = "cpu-workers";
        cpu_entry.type = DeviceType::Cpu;
        cpu_entry.tiles_executed = cpu_tiles;
        cpu_entry.execute_time_ms = steady_ms_since(cpu_start) + fallback_ms;
        telemetry.devices.push_back(std::move(cpu_entry));
    }
    telemetry.cpu_tiles = cpu_tiles;

    // Deterministic reduction in tile order: the device split cannot change
    // checksum, min or max.
    f64 checksum = 0.0;
    f64 min_value = std::numeric_limits<f64>::infinity();
    f64 max_value = -std::numeric_limits<f64>::infinity();
    for (const auto& result : results) {
        checksum += result.value;
        min_value = std::min(min_value, result.value);
        max_value = std::max(max_value, result.value);
    }
    telemetry.checksum = checksum;
    telemetry.min_value = min_value;
    telemetry.max_value = max_value;
    telemetry.total_time_ms = steady_ms_since(total_start);

    if (telemetry.gpu_backend_used) {
        telemetry.gpu_backend_status =
            "hybrid dispatch active: " + std::to_string(telemetry.gpu_tiles) + " GPU tile(s), " +
            std::to_string(telemetry.cpu_tiles) + " CPU tile(s)";
    } else if (settings_.mode == DispatchMode::CpuOnly) {
        telemetry.gpu_backend_status = "cpu-only mode requested";
    } else {
        telemetry.gpu_backend_status = "no GPU backend registered; CPU backend used";
    }
    return telemetry;
}

ComputeTelemetry HybridScheduler::run_builtin_profile() {
    return run([](u32 tile, u32 tile_count, u32 iterations) {
        return environment_noise_kernel(tile, tile_count, iterations);
    });
}

} // namespace compute
} // namespace neon
