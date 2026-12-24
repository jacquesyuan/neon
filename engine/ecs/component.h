// =============================================================================
// NEON Engine - component type registry
// =============================================================================
#pragma once

#include "core/types.h"

namespace neon {
namespace ecs {

using ComponentId = u32;

// Each distinct component struct gets a stable, process-unique id via a
// templated counter.
inline ComponentId& component_id_counter() {
    static ComponentId c = 0;
    return c;
}

template <typename T>
ComponentId component_id() {
    static ComponentId id = component_id_counter()++;
    return id;
}

// Strongly-typed tag to register a component. Usage:
//   struct Position { NEON_COMPONENT(Position); Vec3 p; };
#define NEON_COMPONENT(TypeName)                              \
    static ::neon::ecs::ComponentId static_component_id() {  \
        return ::neon::ecs::component_id<TypeName>();        \
    }

} // namespace ecs
} // namespace neon
