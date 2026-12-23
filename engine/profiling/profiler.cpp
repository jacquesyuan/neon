#include "profiling/profiler.h"

#include "core/platform/process.h"
#include "core/platform/time.h"
#include "serialization/json.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <utility>

namespace neon {
namespace profiling {
namespace {

json::Value unsigned_number(u64 value) {
    return json::Value(static_cast<double>(value));
}

json::Value signed_number(i64 value) {
    return json::Value(static_cast<double>(value));
}

std::string csv_escape(const std::string& value) {
    if (value.find_first_of(",\"\n\r") == std::string::npos) return value;
    std::string result = "\"";
    for (char c : value) {
        if (c == '"') result += "\"\"";
        else result += c;
    }
    result += '"';
    return result;
}

} // namespace

void Profiler::record(const std::string& name, i64 elapsed_ns) {
    const i64 duration = std::max<i64>(elapsed_ns, 0);
    std::scoped_lock lock(mutex_);
    auto& entry = entries_[name.empty() ? "unnamed" : name];
    if (entry.count == 0) {
        entry.min_ns = duration;
        entry.max_ns = duration;
    } else {
        entry.min_ns = std::min(entry.min_ns, duration);
        entry.max_ns = std::max(entry.max_ns, duration);
    }
    ++entry.count;
    entry.total_ns += duration;
    entry.last_ns = duration;
}

void Profiler::reset() {
    std::scoped_lock lock(mutex_);
    entries_.clear();
}

std::vector<Sample> Profiler::snapshot() const {
    std::scoped_lock lock(mutex_);
    std::vector<Sample> result;
    result.reserve(entries_.size());
    for (const auto& item : entries_) {
        const auto& entry = item.second;
        result.push_back(Sample{item.first, entry.count, entry.total_ns, entry.min_ns,
                                entry.max_ns, entry.last_ns});
    }
    return result;
}

std::string Profiler::to_json() const {
    const auto samples = snapshot();
    json::Value root(json::Type::Object);
    json::Value process(json::Type::Object);
    const ProcessSnapshot process_snapshot = capture_process_snapshot();
    process["pid"] = signed_number(process_snapshot.pid);
    process["logical_cores"] = unsigned_number(process_snapshot.logical_cores);
    process["cpu_load"] = json::Value(process_snapshot.cpu_load);
    process["process_memory_bytes"] = unsigned_number(process_snapshot.process_memory_bytes);
    process["total_memory_bytes"] = unsigned_number(process_snapshot.total_memory_bytes);
    process["timestamp_ns"] = signed_number(process_snapshot.timestamp_ns);
    root["process"] = std::move(process);

    json::Value sample_array(json::Type::Array);
    for (const auto& sample : samples) {
        json::Value item(json::Type::Object);
        item["name"] = json::Value(sample.name);
        item["count"] = unsigned_number(sample.count);
        item["total_ms"] = json::Value(sample.total_ms());
        item["average_ms"] = json::Value(sample.average_ms());
        item["min_ms"] = json::Value(sample.min_ms());
        item["max_ms"] = json::Value(sample.max_ms());
        item["last_ms"] = json::Value(sample.last_ms());
        sample_array.push_back(std::move(item));
    }
    root["cpu_samples"] = std::move(sample_array);
    root["gpu_status"] = json::Value("unavailable: no GPU backend is active");
    return json::stringify(root, 2);
}

std::string Profiler::to_csv() const {
    std::ostringstream output;
    output << "name,count,total_ms,average_ms,min_ms,max_ms,last_ms\n";
    output << std::fixed << std::setprecision(6);
    for (const auto& sample : snapshot()) {
        output << csv_escape(sample.name) << ',' << sample.count << ','
               << sample.total_ms() << ',' << sample.average_ms() << ','
               << sample.min_ms() << ',' << sample.max_ms() << ','
               << sample.last_ms() << '\n';
    }
    return output.str();
}

ScopeTimer Profiler::scope(const std::string& name) {
    return ScopeTimer(*this, name);
}

ScopeTimer::ScopeTimer(Profiler& profiler, std::string name)
    : profiler_(&profiler), name_(std::move(name)), start_ns_(time::monotonic_ns()), active_(true) {}

ScopeTimer::~ScopeTimer() {
    stop();
}

ScopeTimer::ScopeTimer(ScopeTimer&& other) noexcept
    : profiler_(std::exchange(other.profiler_, nullptr)),
      name_(std::move(other.name_)), start_ns_(other.start_ns_), active_(other.active_) {
    other.active_ = false;
}

ScopeTimer& ScopeTimer::operator=(ScopeTimer&& other) noexcept {
    if (this == &other) return *this;
    stop();
    profiler_ = std::exchange(other.profiler_, nullptr);
    name_ = std::move(other.name_);
    start_ns_ = other.start_ns_;
    active_ = other.active_;
    other.active_ = false;
    return *this;
}

void ScopeTimer::stop() {
    if (!active_ || !profiler_) return;
    const i64 elapsed = time::monotonic_ns() - start_ns_;
    profiler_->record(name_, elapsed);
    active_ = false;
    profiler_ = nullptr;
}

ProcessSnapshot capture_process_snapshot() {
    ProcessSnapshot result;
    result.pid = process::pid();
    result.logical_cores = process::hw_concurrency();
    result.cpu_load = process::cpu_load();
    result.process_memory_bytes = process::process_memory_usage_bytes();
    result.total_memory_bytes = process::total_physical_memory_bytes();
    result.timestamp_ns = time::now_ns();
    return result;
}

} // namespace profiling
} // namespace neon
