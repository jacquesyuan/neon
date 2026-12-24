// =============================================================================
// NEON Engine - C ABI surface. This header is valid ISO C so C hosts, plugins
// and FFI layers (Python ctypes, C#, Rust) can embed NEON subsystems without a
// C++ compiler. The engine language is C++20; this ABI is the supported C
// entry point and is kept deliberately small and stable.
// =============================================================================
#ifndef NEON_C_API_H
#define NEON_C_API_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Version string of the engine library, e.g. "0.1.0". The pointer stays valid
 * for the lifetime of the process; do not free it. */
const char* neon_engine_version(void);

/* Device enumeration. Returns the total number of compute devices the hybrid
 * scheduler can see (the CPU is always present). *gpu_out, when non-NULL,
 * receives the number of detected GPU devices. Detection is real: on Linux,
 * DRM render nodes and Vulkan ICD files are enumerated; nothing is fabricated. */
int neon_compute_device_count(int* gpu_out);

/* Run the built-in deterministic compute profile through the hybrid scheduler
 * and write its JSON telemetry (tiles, per-device timings, checksum) into
 * `out`. `tiles` and `iterations` control workload size (minimum 1). Returns
 * 0 on success, or the negative required buffer size when `out_size` is too
 * small. */
int neon_compute_profile_json(int tiles, int iterations, char* out, int out_size);

/* Free a string handed out by this API (reserved for future alloc-returning
 * functions; passing NULL is a no-op). */
void neon_free_string(char* str);

#ifdef __cplusplus
} // extern "C"
#endif

#endif /* NEON_C_API_H */
