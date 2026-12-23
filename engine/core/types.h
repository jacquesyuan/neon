// =============================================================================
// NEON Engine - fundamental types and handle definitions
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

namespace neon {

using i8  = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

using u8  = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using f32 = float;
using f64 = double;

using usize = std::size_t;

constexpr f32  F32_MAX = std::numeric_limits<f32>::max();
constexpr f32  F32_MIN = std::numeric_limits<f32>::lowest();
constexpr f32  F32_INF = std::numeric_limits<f32>::infinity();
constexpr f32  F32_EPS = 1.0e-5f;
constexpr f64  PI_D    = 3.14159265358979323846;
constexpr f32  PI      = static_cast<f32>(PI_D);
constexpr f32  TWO_PI  = 2.0f * PI;
constexpr f32  HALF_PI = 0.5f * PI;
constexpr f32  DEG2RAD = PI / 180.0f;
constexpr f32  RAD2DEG = 180.0f / PI;

// A generic, type-safe, 32-bit handle. The upper 8 bits hold a generation
// counter used to detect stale references after an index is recycled.
template <typename Tag>
struct Handle {
    u32 value = 0;

    constexpr Handle() = default;
    constexpr explicit Handle(u32 v) : value(v) {}

    [[nodiscard]] u32 index() const { return value & 0x00FFFFFFu; }
    [[nodiscard]] u8  generation() const { return static_cast<u8>(value >> 24); }

    [[nodiscard]] bool valid() const { return value != 0; }
    constexpr static Handle invalid() { return Handle{0}; }

    bool operator==(const Handle& o) const { return value == o.value; }
    bool operator!=(const Handle& o) const { return value != o.value; }
};

} // namespace neon
