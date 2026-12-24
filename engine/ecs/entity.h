// =============================================================================
// NEON Engine - entity identifiers
// =============================================================================
#pragma once

#include "core/types.h"
#include <functional>

namespace neon {
namespace ecs {

// A 64-bit entity: lower 32 bits = index into the entity table, upper 32 bits
// = generation, used to invalidate handles after an index is recycled.
struct Entity {
    u64 value = 0;

    constexpr Entity() = default;
    constexpr Entity(u32 index, u32 generation)
        : value(static_cast<u64>(generation) << 32 | index) {}

    u32 index() const { return static_cast<u32>(value & 0xFFFFFFFFu); }
    u32 generation() const { return static_cast<u32>(value >> 32); }

    bool operator==(const Entity& o) const { return value == o.value; }
    bool operator!=(const Entity& o) const { return value != o.value; }
    bool valid() const { return value != 0; }

    static constexpr Entity null() { return Entity{}; }
};

} // namespace ecs
} // namespace neon

namespace std {
template <>
struct hash<neon::ecs::Entity> {
    size_t operator()(const neon::ecs::Entity& e) const noexcept {
        return hash<uint64_t>()(e.value);
    }
};
} // namespace std
