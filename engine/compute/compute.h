// =============================================================================
// NEON Engine - hybrid CPU/GPU compute coordination. Devices are probed from
// real system sources, workloads are tiled and dispatched across backends, and
// a GPU backend supplied by a platform integration (e.g. Vulkan compute) can be
// registered at runtime. No GPU backend is bundled: when none is registered the
// scheduler runs every tile on the CPU job system and reports that honestly.
// =============================================================================
#pragma once

#include "core/types.h"
#include "jobs/job_system.h"
#include "serialization/json.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace neon {
namespace compute {

// ---- Devices --------------------------------------------------------------------

enum class DeviceType { Cpu, Gpu };

struct DeviceInfo {
    DeviceType type = DeviceType::Cpu;
    std::string name;
    u32 units = 1;        // CPU: hardware threads; GPU: compute units when known
    bool backend_ready = false; // true only when a real backend can execute work
    std::string detail;   // detection source, e.g. "/sys/class/drm"
};

// Honest device enumeration. The CPU is always present (std::thread counts).
// GPUs are detected through real system sources (Linux DRM render nodes,
// Vulkan installable client driver JSONs); detection alone does not mean a
// compute backend is loaded, so `backend_ready` stays false until a backend
// is registered on the scheduler.
std::vector<DeviceInfo> probe_devices();
usize cpu_device_count(const std::vector<DeviceInfo>& devices);
usize gpu_device_count(const std::vector<DeviceInfo>& devices);

// ---- Settings ---------------------------------------------------------------------

enum class DispatchMode { Auto, CpuOnly, GpuOffload };

const char* dispatch_mode_name(DispatchMode mode);
bool dispatch_mode_from_name(const std::string& name, DispatchMode& out_mode);

struct ComputeSettings {
    DispatchMode mode = DispatchMode::Auto;
    f32 gpu_tile_fraction = 0.25f; // Auto mode: fraction of tiles offered to GPU
    u32 tile_count = 128;          // workload tiles for profiles and tests
    u32 kernel_iterations = 512;   // per-tile loop iterations (work size)
    u32 cpu_threads = 0;           // 0 = detected hardware concurrency

    json::Value to_json() const;
    static ComputeSettings from_json(const json::Value& value, std::string* error = nullptr);
};

// ---- Backends -----------------------------------------------------------------------

// A compute backend executes tile ranges of a tiled workload. The engine ships
// a real CPU backend on top of the job system; GPU backends are supplied by
// platform integrations. A backend that cannot execute a range must throw so
// the scheduler can re-dispatch those tiles to the CPU.
class IComputeBackend {
public:
    virtual ~IComputeBackend() = default;

    virtual std::string name() const = 0;
    virtual DeviceType device_type() const = 0;
    virtual bool available() const = 0;

    // Execute fn(tile_index) for every tile in [begin, end). Implementations
    // must run all tiles or throw; partial execution is reported as failure.
    virtual void execute(u32 begin, u32 end, const std::function<void(u32)>& fn) = 0;
};

// Real CPU backend: distributes tiles across the job system worker pool.
class CpuBackend final : public IComputeBackend {
public:
    explicit CpuBackend(jobs::JobSystem& jobs) : jobs_(jobs) {}

    std::string name() const override { return "cpu-workers"; }
    DeviceType device_type() const override { return DeviceType::Cpu; }
    bool available() const override { return true; }
    void execute(u32 begin, u32 end, const std::function<void(u32)>& fn) override;

private:
    jobs::JobSystem& jobs_;
};

// ---- Workload ------------------------------------------------------------------------

// Result of one tile. Kernels must be pure so any device can execute them.
struct TileResult {
    f64 value = 0.0;
};

using TileKernel = std::function<TileResult(u32 tile_index, u32 tile_count, u32 iterations)>;

// Built-in deterministic kernel: layered value-noise integration per tile.
// Identical inputs always produce identical values, so aggregates stay stable
// no matter which device executed a tile.
TileResult environment_noise_kernel(u32 tile_index, u32 tile_count, u32 iterations);

// ---- Telemetry ------------------------------------------------------------------------

struct DeviceTelemetry {
    std::string backend_name;
    DeviceType type = DeviceType::Cpu;
    u32 tiles_executed = 0;
    double execute_time_ms = 0.0;
};

struct ComputeTelemetry {
    std::string mode = "auto";
    u32 tiles_total = 0;
    u32 gpu_tiles = 0;
    u32 cpu_tiles = 0;
    u32 fallback_tiles = 0; // tiles re-dispatched to CPU after a backend failure
    f64 checksum = 0.0;
    f64 min_value = 0.0;
    f64 max_value = 0.0;
    double total_time_ms = 0.0;
    bool gpu_backend_used = false;
    std::string gpu_backend_status = "no GPU backend registered; CPU backend used";
    std::vector<DeviceTelemetry> devices;

    json::Value to_json() const;
    std::string to_json_string() const;
};

// ---- Hybrid scheduler -------------------------------------------------------------------

// Coordinates one tiled workload across registered backends. Tile results are
// combined in tile order, so aggregate checksum/min/max are deterministic for
// a given tile count and iteration count regardless of the device split.
class HybridScheduler {
public:
    explicit HybridScheduler(const ComputeSettings& settings = ComputeSettings{});
    ~HybridScheduler();

    HybridScheduler(const HybridScheduler&) = delete;
    HybridScheduler& operator=(const HybridScheduler&) = delete;

    void set_settings(const ComputeSettings& settings);
    const ComputeSettings& settings() const { return settings_; }

    // Register a platform GPU backend (e.g. Vulkan compute). nullptr clears it.
    void set_gpu_backend(std::shared_ptr<IComputeBackend> backend);
    std::shared_ptr<IComputeBackend> gpu_backend() const { return gpu_backend_; }

    jobs::JobSystem& jobs() { return *jobs_; }

    // Run kernel over settings.tile_count tiles and return measured telemetry.
    ComputeTelemetry run(const TileKernel& kernel);

    // Convenience: run the built-in noise kernel and return telemetry.
    ComputeTelemetry run_builtin_profile();

private:
    u32 gpu_tile_budget(u32 tiles) const;

    ComputeSettings settings_;
    std::shared_ptr<IComputeBackend> gpu_backend_;
    jobs::JobSystem* jobs_;
    bool owns_jobs_ = false;
};

} // namespace compute
} // namespace neon
