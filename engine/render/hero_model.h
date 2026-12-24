// =============================================================================
// NEON Engine - original hero model generators
// =============================================================================
// Builds multi-material game-ready models from scratch and exports them as
// GLB 2.0: "NEON Interceptor" sports car and "NEON Runner" character.
// =============================================================================
#pragma once

#include "render/glb_io.h"

namespace neon {
namespace render {

// Create the "NEON Interceptor" sports car (forward = +Z, up = +Y, metres).
GlbDocument create_interceptor_car();

// Create the "NEON Runner" character (forward = +Z, up = +Y, metres).
GlbDocument create_runner_character();

} // namespace render
} // namespace neon
