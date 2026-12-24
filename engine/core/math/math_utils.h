// =============================================================================
// NEON Engine - scalar math utilities
// =============================================================================
#pragma once

#include "core/types.h"
#include <algorithm>
#include <cmath>

namespace neon {
namespace math {

template <typename T>
constexpr T clamp(T v, T lo, T hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

template <typename T>
constexpr T lerp(T a, T b, T t) {
    return a + (b - a) * t;
}

template <typename T>
constexpr T saturate(T v) {
    return clamp(v, T(0), T(1));
}

inline f32 fract(f32 x) { return x - std::floor(x); }

// Smoothstep on [edge0, edge1].
inline f32 smoothstep(f32 e0, f32 e1, f32 x) {
    if (e0 == e1) return x < e0 ? 0.0f : 1.0f;
    f32 t = saturate((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

// Move `current` toward `target` by at most `max_delta`.
inline f32 move_toward(f32 current, f32 target, f32 max_delta) {
    const f32 distance = std::abs(max_delta);
    f32 d = target - current;
    if (std::abs(d) <= distance) return target;
    return current + std::copysign(distance, d);
}

inline bool approx_eq(f32 a, f32 b, f32 eps = F32_EPS) {
    return std::abs(a - b) <= eps * (1.0f + std::max(std::abs(a), std::abs(b)));
}

// Hash a 32-bit id into [0,1) — used by particle/random systems.
inline f32 hash01(u32 n) {
    n = (n << 13) ^ n;
    n = n * (n * n * 15731u + 789221u) + 1376312589u;
    return static_cast<f32>((n & 0x7fffffff) >> 8) / 8388608.0f;
}

inline f32 rand_range(u32& state, f32 lo, f32 hi) {
    // xorshift32
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    f32 r = static_cast<f32>(state) / static_cast<f32>(0xffffffffu);
    return lo + (hi - lo) * r;
}

} // namespace math
} // namespace neon
