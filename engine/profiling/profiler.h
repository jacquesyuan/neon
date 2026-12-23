// =============================================================================
// NEON Engine - CPU profiling and structured telemetry
// =============================================================================
#pragma once

#include "core/types.h"

#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace neon {
namespace profiling {

struct Sample {
    std::string name;
    u64 count = 0;
    i64 total_ns = 0;
    i64 min_ns = 0;
    i64 max_ns = 0;
    i64 last_ns = 0;

    double average_ms() const {
        return count == 0 ? 0.0 : static_cast<double>(total_ns) / static_cast<double>(count) / 1e6;
    }
    double total_ms() const { return static_cast<double>(total_ns) / 1e6; }
    double min_ms() const { return static_cast<double>(min_ns) / 1e6; }
    double max_ms() const { return static_cast<double>(max_ns) / 1e6; }
    double last_ms() const { return static_cast<double>(last_ns) / 1e6; }
};

struct ProcessSnapshot {
    i64 pid = 0;
    u32 logical_cores = 0;
    double cpu_load = 0.0;
    u64 process_memory_bytes = 0;
    u64 total_memory_bytes = 0;
    i64 timestamp_ns = 0;
};

class ScopeTimer;

class Profiler {
public:
    void record(const std::string& name, i64 elapsed_ns);
    void reset();
    std::vector<Sample> snapshot() const;
    std::string to_json() const;
    std::string to_csv() const;
    ScopeTimer scope(const std::string& name);

private:
    struct Entry {
        u64 count = 0;
        i64 total_ns = 0;
        i64 min_ns = 0;
        i64 max_ns = 0;
        i64 last_ns = 0;
    };
    mutable std::mutex mutex_;
    std::map<std::string, Entry> entries_;
};

// RAII timer. Moving a scope transfers ownership of the recording.
class ScopeTimer {
public:
    ScopeTimer(Profiler& profiler, std::string name);
    ~ScopeTimer();
    ScopeTimer(const ScopeTimer&) = delete;
    ScopeTimer& operator=(const ScopeTimer&) = delete;
    ScopeTimer(ScopeTimer&& other) noexcept;
    ScopeTimer& operator=(ScopeTimer&& other) noexcept;
    void stop();

private:
    Profiler* profiler_ = nullptr;
    std::string name_;
    i64 start_ns_ = 0;
    bool active_ = false;
};

ProcessSnapshot capture_process_snapshot();

} // namespace profiling
} // namespace neon
