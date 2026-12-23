// =============================================================================
// NEON Engine - time utilities
// =============================================================================
#pragma once

#include <cstdint>
#include <string>

namespace neon {
namespace time {

using Timestamp = int64_t; // nanoseconds since epoch

Timestamp now_ns();                 // wall clock, ns
double now_seconds();               // wall clock, seconds (double)

// High-resolution monotonic clock (not affected by wall-clock adjustments).
Timestamp monotonic_ns();
double monotonic_seconds();

// Stopwatch: measures wall time between start() and elapsed().
class Stopwatch {
public:
    Stopwatch() { start(); }
    void start() { start_ns_ = monotonic_ns(); }
    // Returns elapsed seconds since last start().
    double elapsed() const {
        return static_cast<double>(monotonic_ns() - start_ns_) / 1e9;
    }
    int64_t elapsed_ns() const { return monotonic_ns() - start_ns_; }
    // Restart and return the elapsed time of the previous run.
    double reset() {
        int64_t now = monotonic_ns();
        double e = static_cast<double>(now - start_ns_) / 1e9;
        start_ns_ = now;
        return e;
    }
private:
    int64_t start_ns_ = 0;
};

// Convert a nanosecond timestamp into "HH:MM:SS.mmm" for telemetry output.
std::string format_hms(Timestamp ns);

} // namespace time
} // namespace neon
