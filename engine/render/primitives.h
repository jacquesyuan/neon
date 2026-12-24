// =============================================================================
// NEON Engine - procedural mesh generation. Models are created fully from
// scratch (parametric primitives and noise terrain) with real vertex data,
// normals and triangulated indices; results can be exported to OBJ.
// =============================================================================
#pragma once

#include "render/render_types.h"

#include <string>

namespace neon {
namespace render {

// Terrain generation noise flavor.
enum class TerrainStyle { Hills, Mountains, Dunes, Islands };

struct PrimitiveParams {
    f32 size = 1.0f;          // box half extent / sphere radius / torus tube radius factor
    f32 height = 1.0f;        // cylinder/capsule half height
    f32 inner_radius = 0.35f; // torus ring radius
    u32 segments = 24;        // angular segments (min 3)
    u32 rings = 16;           // vertical segments for spheres/capsules (min 2)
    u32 grid_x = 16;         // terrain/plane grid resolution (min 2)
    u32 grid_z = 16;
    f32 terrain_amplitude = 1.5f;
    u32 terrain_octaves = 4;  // FBM octaves (min 1, max 8)
    TerrainStyle terrain_style = TerrainStyle::Hills;
    u32 seed = 1;             // deterministic noise seed
};

// Generate a mesh entirely from parameters; no external data is read.
Mesh create_box(const PrimitiveParams& params);
Mesh create_sphere(const PrimitiveParams& params);
Mesh create_capsule(const PrimitiveParams& params);
Mesh create_cylinder(const PrimitiveParams& params);
Mesh create_torus(const PrimitiveParams& params);
Mesh create_plane_grid(const PrimitiveParams& params);
Mesh create_terrain(const PrimitiveParams& params);

// Dispatch by name (box|sphere|capsule|cylinder|torus|plane|terrain).
// Returns false and fills *error for an unknown shape name.
bool create_model_by_name(const std::string& name, const PrimitiveParams& params, Mesh& out,
                           std::string* error = nullptr);

// Simple deterministic 2D value-noise + FBM used by terrain generation.
f32 fbm_noise_2d(f32 x, f32 z, u32 octaves, u32 seed);

} // namespace render
} // namespace neon
