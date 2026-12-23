#include "core/platform/time.h"

#include <chrono>

namespace neon {
namespace time {

Timestamp now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

double now_seconds() { return static_cast<double>(now_ns()) / 1e9; }

Timestamp monotonic_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

double monotonic_seconds() { return static_cast<double>(monotonic_ns()) / 1e9; }

std::string format_hms(Timestamp ns) {
    int64_t total_ms = ns / 1'000'000;
    int64_t ms = total_ms % 1000;
    int64_t total_s = total_ms / 1000;
    int64_t s = total_s % 60;
    int64_t m = (total_s / 60) % 60;
    int64_t h = total_s / 3600;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld.%03lld",
                  (long long)h, (long long)m, (long long)s, (long long)ms);
    return buf;
}

} // namespace time
} // namespace neon
