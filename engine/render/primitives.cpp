// =============================================================================
// NEON Engine - procedural mesh generation implementation
// =============================================================================
#include "render/primitives.h"

#include <algorithm>
#include <cmath>

namespace neon {
namespace render {

namespace {

void push_vertex(Mesh& mesh, const math::Vec3& position, const math::Vec3& normal,
                 const math::Vec2& uv) {
    Vertex vertex;
    vertex.position = position;
    vertex.normal = normal;
    vertex.uv = uv;
    mesh.vertices.push_back(vertex);
}

void push_triangle(Mesh& mesh, u32 a, u32 b, u32 c) {
    mesh.indices.push_back(a);
    mesh.indices.push_back(b);
    mesh.indices.push_back(c);
}

// Deterministic integer hash to a float in [0, 1).
f32 hash_noise_2d(i32 x, i32 z, u32 seed) {
    u32 h = static_cast<u32>(x) * 374761393u + static_cast<u32>(z) * 668265263u +
            seed * 2246822519u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h = h ^ (h >> 16u);
    return static_cast<f32>(h & 0x00FFFFFFu) / static_cast<f32>(0x01000000u);
}

// Smooth value noise with bilinear + smoothstep interpolation.
f32 value_noise_2d(f32 x, f32 z, u32 seed) {
    const i32 xi = static_cast<i32>(std::floor(x));
    const i32 zi = static_cast<i32>(std::floor(z));
    const f32 tx = x - static_cast<f32>(xi);
    const f32 tz = z - static_cast<f32>(zi);
    const f32 sx = tx * tx * (3.0f - 2.0f * tx);
    const f32 sz = tz * tz * (3.0f - 2.0f * tz);
    const f32 n00 = hash_noise_2d(xi, zi, seed);
    const f32 n10 = hash_noise_2d(xi + 1, zi, seed);
    const f32 n01 = hash_noise_2d(xi, zi + 1, seed);
    const f32 n11 = hash_noise_2d(xi + 1, zi + 1, seed);
    const f32 nx0 = n00 + (n10 - n00) * sx;
    const f32 nx1 = n01 + (n11 - n01) * sx;
    return nx0 + (nx1 - nx0) * sz;
}

} // namespace

f32 fbm_noise_2d(f32 x, f32 z, u32 octaves, u32 seed) {
    const u32 clamped_octaves = std::clamp(octaves, 1u, 8u);
    f32 sum = 0.0f;
    f32 amplitude = 1.0f;
    f32 frequency = 1.0f;
    f32 norm = 0.0f;
    for (u32 octave = 0; octave < clamped_octaves; ++octave) {
        sum += amplitude * value_noise_2d(x * frequency, z * frequency, seed + octave * 131u);
        norm += amplitude;
        amplitude *= 0.5f;
        frequency *= 2.0f;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

Mesh create_box(const PrimitiveParams& params) {
    Mesh mesh;
    const f32 s = std::max(0.001f, params.size);
    const math::Vec3 corners[8] = {
        {-s, -s, -s}, {+s, -s, -s}, {+s, -s, +s}, {-s, -s, +s},
        {-s, +s, -s}, {+s, +s, -s}, {+s, +s, +s}, {-s, +s, +s},
    };
    // face: {v0, v1, v2, v3, normal}
    static const u32 faces[6][4] = {
        {3, 2, 6, 7}, // +Z front
        {1, 0, 4, 5}, // -Z back
        {2, 1, 5, 6}, // +X right
        {0, 3, 7, 4}, // -X left
        {7, 6, 5, 4}, // +Y top
        {0, 1, 2, 3}, // -Y bottom
    };
    static const math::Vec3 normals[6] = {
        {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0},
    };
    static const math::Vec2 face_uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (u32 face = 0; face < 6; ++face) {
        const u32 base = static_cast<u32>(mesh.vertices.size());
        for (u32 i = 0; i < 4; ++i)
            push_vertex(mesh, corners[faces[face][i]], normals[face], face_uvs[i]);
        push_triangle(mesh, base + 0, base + 1, base + 2);
        push_triangle(mesh, base + 0, base + 2, base + 3);
    }
    return mesh;
}

Mesh create_sphere(const PrimitiveParams& params) {
    Mesh mesh;
    const f32 radius = std::max(0.001f, params.size);
    const u32 segments = std::max(3u, params.segments);
    const u32 rings = std::max(3u, params.rings);
    for (u32 ring = 0; ring <= rings; ++ring) {
        const f32 v = static_cast<f32>(ring) / static_cast<f32>(rings);
        const f32 phi = v * PI;
        for (u32 seg = 0; seg <= segments; ++seg) {
            const f32 u = static_cast<f32>(seg) / static_cast<f32>(segments);
            const f32 theta = u * TWO_PI;
            const f32 sin_phi = std::sin(phi);
            const math::Vec3 normal(std::cos(theta) * sin_phi, std::cos(phi),
                                     std::sin(theta) * sin_phi);
            push_vertex(mesh, normal * radius, normal, math::Vec2(u, v));
        }
    }
    const auto index = [&](u32 ring, u32 seg) -> u32 {
        return ring * (segments + 1) + seg;
    };
    for (u32 ring = 0; ring < rings; ++ring) {
        for (u32 seg = 0; seg < segments; ++seg) {
            push_triangle(mesh, index(ring, seg), index(ring + 1, seg), index(ring + 1, seg + 1));
            push_triangle(mesh, index(ring, seg), index(ring + 1, seg + 1), index(ring, seg + 1));
        }
    }
    return mesh;
}

Mesh create_capsule(const PrimitiveParams& params) {
    Mesh mesh;
    const f32 radius = std::max(0.001f, params.size);
    const f32 half_height = std::max(0.0f, params.height);
    const u32 segments = std::max(3u, params.segments);
    const u32 rings = std::max(4u, params.rings);
    // Hemisphere rings on top and bottom plus the cylindrical middle band.
    for (u32 half = 0; half < 2; ++half) {
        const f32 sign = half == 0 ? 1.0f : -1.0f;
        for (u32 ring = 0; ring <= rings; ++ring) {
            const f32 phi = (static_cast<f32>(ring) / static_cast<f32>(rings)) * HALF_PI;
            const f32 y = sign * (half_height + radius * std::sin(phi));
            const f32 ring_radius = radius * std::cos(phi);
            for (u32 seg = 0; seg <= segments; ++seg) {
                const f32 u = static_cast<f32>(seg) / static_cast<f32>(segments);
                const f32 theta = u * TWO_PI;
                const math::Vec3 normal(std::cos(theta) * std::cos(phi),
                                         sign * std::sin(phi),
                                         std::sin(theta) * std::cos(phi));
                push_vertex(mesh, math::Vec3(normal.x * ring_radius, y, normal.z * ring_radius),
                            normal, math::Vec2(u, 0.5f * (sign + 1.0f)));
            }
        }
    }
    const u32 row_count = rings + 1;
    const auto index = [&](u32 half, u32 ring, u32 seg) -> u32 {
        return (half * row_count + ring) * (segments + 1) + seg;
    };
    for (u32 ring = 0; ring < rings; ++ring) {
        for (u32 seg = 0; seg < segments; ++seg) {
            push_triangle(mesh, index(0, ring, seg), index(0, ring + 1, seg),
                          index(0, ring + 1, seg + 1));
            push_triangle(mesh, index(0, ring, seg), index(0, ring + 1, seg + 1),
                          index(0, ring, seg + 1));
            push_triangle(mesh, index(1, rings - ring, seg), index(1, rings - ring - 1, seg),
                          index(1, rings - ring - 1, seg + 1));
            push_triangle(mesh, index(1, rings - ring, seg), index(1, rings - ring - 1, seg + 1),
                          index(1, rings - ring, seg + 1));
        }
    }
    // Middle band connecting both base rings.
    for (u32 seg = 0; seg < segments; ++seg) {
        push_triangle(mesh, index(0, rings, seg), index(0, rings, seg + 1),
                      index(1, rings, seg));
        push_triangle(mesh, index(0, rings, seg + 1), index(1, rings, seg + 1),
                      index(1, rings, seg));
    }
    return mesh;
}

Mesh create_cylinder(const PrimitiveParams& params) {
    Mesh mesh;
    const f32 radius = std::max(0.001f, params.size);
    const f32 half_height = std::max(0.001f, params.height);
    const u32 segments = std::max(3u, params.segments);
    // Side wall.
    for (u32 seg = 0; seg <= segments; ++seg) {
        const f32 u = static_cast<f32>(seg) / static_cast<f32>(segments);
        const f32 theta = u * TWO_PI;
        const math::Vec3 normal(std::cos(theta), 0.0f, std::sin(theta));
        push_vertex(mesh, normal * radius + math::Vec3(0, +half_height, 0), normal,
                    math::Vec2(u, 1.0f));
        push_vertex(mesh, normal * radius + math::Vec3(0, -half_height, 0), normal,
                    math::Vec2(u, 0.0f));
    }
    for (u32 seg = 0; seg < segments; ++seg) {
        const u32 top_a = seg * 2, bottom_a = seg * 2 + 1;
        const u32 top_b = (seg + 1) * 2, bottom_b = (seg + 1) * 2 + 1;
        push_triangle(mesh, top_a, bottom_a, bottom_b);
        push_triangle(mesh, top_a, bottom_b, top_b);
    }
    // Caps.
    const u32 top_center = static_cast<u32>(mesh.vertices.size());
    push_vertex(mesh, math::Vec3(0, +half_height, 0), math::Vec3(0, 1, 0), math::Vec2(0.5f, 0.5f));
    const u32 bottom_center = static_cast<u32>(mesh.vertices.size());
    push_vertex(mesh, math::Vec3(0, -half_height, 0), math::Vec3(0, -1, 0),
                math::Vec2(0.5f, 0.5f));
    const u32 cap_ring = static_cast<u32>(mesh.vertices.size());
    for (u32 seg = 0; seg <= segments; ++seg) {
        const f32 u = static_cast<f32>(seg) / static_cast<f32>(segments);
        const f32 theta = u * TWO_PI;
        const math::Vec3 ring(std::cos(theta) * radius, 0.0f, std::sin(theta) * radius);
        push_vertex(mesh, ring + math::Vec3(0, +half_height, 0), math::Vec3(0, 1, 0),
                    math::Vec2(u, 1.0f));
        push_vertex(mesh, ring + math::Vec3(0, -half_height, 0), math::Vec3(0, -1, 0),
                    math::Vec2(u, 0.0f));
    }
    for (u32 seg = 0; seg < segments; ++seg) {
        push_triangle(mesh, top_center, cap_ring + seg * 2, cap_ring + (seg + 1) * 2);
        push_triangle(mesh, bottom_center, cap_ring + (seg + 1) * 2 + 1, cap_ring + seg * 2 + 1);
    }
    return mesh;
}

Mesh create_torus(const PrimitiveParams& params) {
    Mesh mesh;
    const f32 ring_radius = std::max(0.05f, params.inner_radius);
    const f32 tube_radius = std::max(0.02f, params.size * 0.25f);
    const u32 segments = std::max(3u, params.segments);
    const u32 rings = std::max(3u, params.rings);
    for (u32 ring = 0; ring <= rings; ++ring) {
        const f32 u = static_cast<f32>(ring) / static_cast<f32>(rings);
        const f32 theta = u * TWO_PI;
        for (u32 seg = 0; seg <= segments; ++seg) {
            const f32 v = static_cast<f32>(seg) / static_cast<f32>(segments);
            const f32 phi = v * TWO_PI;
            const f32 cos_t = std::cos(theta), sin_t = std::sin(theta);
            const f32 cos_p = std::cos(phi), sin_p = std::sin(phi);
            const math::Vec3 normal((cos_p * cos_t), sin_p, (cos_p * sin_t));
            const math::Vec3 position = math::Vec3(cos_t * (ring_radius + tube_radius * cos_p),
                                                   tube_radius * sin_p,
                                                   sin_t * (ring_radius + tube_radius * cos_p));
            push_vertex(mesh, position, normal, math::Vec2(u, v));
        }
    }
    const auto index = [&](u32 ring, u32 seg) -> u32 {
        return ring * (segments + 1) + seg;
    };
    for (u32 ring = 0; ring < rings; ++ring) {
        for (u32 seg = 0; seg < segments; ++seg) {
            push_triangle(mesh, index(ring, seg), index(ring + 1, seg), index(ring + 1, seg + 1));
            push_triangle(mesh, index(ring, seg), index(ring + 1, seg + 1), index(ring, seg + 1));
        }
    }
    return mesh;
}

Mesh create_plane_grid(const PrimitiveParams& params) {
    Mesh mesh;
    const f32 extent_x = std::max(0.001f, params.size);
    const f32 extent_z = std::max(0.001f, params.size);
    const u32 grid_x = std::max(2u, params.grid_x);
    const u32 grid_z = std::max(2u, params.grid_z);
    for (u32 iz = 0; iz <= grid_z; ++iz) {
        for (u32 ix = 0; ix <= grid_x; ++ix) {
            const f32 u = static_cast<f32>(ix) / static_cast<f32>(grid_x);
            const f32 v = static_cast<f32>(iz) / static_cast<f32>(grid_z);
            push_vertex(mesh,
                        math::Vec3((u * 2.0f - 1.0f) * extent_x, 0.0f,
                                   (v * 2.0f - 1.0f) * extent_z),
                        math::Vec3(0, 1, 0), math::Vec2(u, v));
        }
    }
    const auto index = [&](u32 ix, u32 iz) -> u32 {
        return iz * (grid_x + 1) + ix;
    };
    for (u32 iz = 0; iz < grid_z; ++iz) {
        for (u32 ix = 0; ix < grid_x; ++ix) {
            push_triangle(mesh, index(ix, iz), index(ix, iz + 1), index(ix + 1, iz + 1));
            push_triangle(mesh, index(ix, iz), index(ix + 1, iz + 1), index(ix + 1, iz));
        }
    }
    return mesh;
}

Mesh create_terrain(const PrimitiveParams& params) {
    Mesh mesh;
    const f32 extent_x = std::max(0.001f, params.size);
    const f32 extent_z = std::max(0.001f, params.size);
    const u32 grid_x = std::max(2u, params.grid_x);
    const u32 grid_z = std::max(2u, params.grid_z);
    const f32 amplitude = params.terrain_amplitude;

    // Height functions per style, all driven by deterministic FBM noise.
    auto height_at = [&](f32 u, f32 v) -> f32 {
        const f32 x = (u * 2.0f - 1.0f) * extent_x;
        const f32 z = (v * 2.0f - 1.0f) * extent_z;
        const f32 nx = x / std::max(1.0f, extent_x * 0.35f);
        const f32 nz = z / std::max(1.0f, extent_z * 0.35f);
        switch (params.terrain_style) {
        case TerrainStyle::Mountains: {
            const f32 base = fbm_noise_2d(nx, nz, params.terrain_octaves, params.seed);
            const f32 ridged = 1.0f - std::abs(base * 2.0f - 1.0f);
            return amplitude * ridged * 1.4f;
        }
        case TerrainStyle::Dunes: {
            const f32 ripple = std::sin((nx * 3.1f + fbm_noise_2d(nx, nz, 2, params.seed) * 4.0f));
            return amplitude * (0.35f + 0.65f * ripple * 0.5f + 0.5f * fbm_noise_2d(nx, nz, 2, params.seed + 7u));
        }
        case TerrainStyle::Islands: {
            const f32 dx = u * 2.0f - 1.0f, dz = v * 2.0f - 1.0f;
            const f32 falloff = std::max(0.0f, 1.0f - std::sqrt(dx * dx + dz * dz));
            return amplitude * (fbm_noise_2d(nx, nz, params.terrain_octaves, params.seed) * 1.3f) *
                   (falloff * falloff) - amplitude * 0.15f;
        }
        case TerrainStyle::Hills:
        default:
            return amplitude * fbm_noise_2d(nx, nz, params.terrain_octaves, params.seed);
        }
    };

    std::vector<f32> heights(static_cast<usize>((grid_x + 1) * (grid_z + 1)), 0.0f);
    for (u32 iz = 0; iz <= grid_z; ++iz) {
        for (u32 ix = 0; ix <= grid_x; ++ix) {
            const f32 u = static_cast<f32>(ix) / static_cast<f32>(grid_x);
            const f32 v = static_cast<f32>(iz) / static_cast<f32>(grid_z);
            heights[iz * (grid_x + 1) + ix] = height_at(u, v);
        }
    }
    for (u32 iz = 0; iz <= grid_z; ++iz) {
        for (u32 ix = 0; ix <= grid_x; ++ix) {
            const f32 u = static_cast<f32>(ix) / static_cast<f32>(grid_x);
            const f32 v = static_cast<f32>(iz) / static_cast<f32>(grid_z);
            push_vertex(mesh,
                        math::Vec3((u * 2.0f - 1.0f) * extent_x, heights[iz * (grid_x + 1) + ix],
                                   (v * 2.0f - 1.0f) * extent_z),
                        math::Vec3(0, 1, 0), math::Vec2(u, v));
        }
    }
    // Recompute smooth normals by averaging adjacent triangle normals.
    const auto position_of = [&](u32 ix, u32 iz) -> math::Vec3 {
        return mesh.vertices[iz * (grid_x + 1) + ix].position;
    };
    for (u32 iz = 0; iz <= grid_z; ++iz) {
        for (u32 ix = 0; ix <= grid_x; ++ix) {
            const math::Vec3 left = position_of(ix > 0 ? ix - 1 : ix, iz);
            const math::Vec3 right = position_of(ix < grid_x ? ix + 1 : ix, iz);
            const math::Vec3 down = position_of(ix, iz > 0 ? iz - 1 : iz);
            const math::Vec3 up = position_of(ix, iz < grid_z ? iz + 1 : iz);
            const math::Vec3 dx_vec = right - left;
            const math::Vec3 dz_vec = up - down;
            math::Vec3 normal = math::cross(dz_vec, dx_vec);
            const f32 len = normal.length();
            if (len < 1e-6f)
                normal = math::Vec3(0, 1, 0);
            else
                normal = normal / len;
            if (normal.y < 0.0f) normal = -normal;
            mesh.vertices[iz * (grid_x + 1) + ix].normal = normal;
        }
    }
    const auto index = [&](u32 ix, u32 iz) -> u32 {
        return iz * (grid_x + 1) + ix;
    };
    for (u32 iz = 0; iz < grid_z; ++iz) {
        for (u32 ix = 0; ix < grid_x; ++ix) {
            push_triangle(mesh, index(ix, iz), index(ix, iz + 1), index(ix + 1, iz + 1));
            push_triangle(mesh, index(ix, iz), index(ix + 1, iz + 1), index(ix + 1, iz));
        }
    }
    return mesh;
}

bool create_model_by_name(const std::string& name, const PrimitiveParams& params, Mesh& out,
                           std::string* error) {
    if (name == "box") out = create_box(params);
    else if (name == "sphere") out = create_sphere(params);
    else if (name == "capsule") out = create_capsule(params);
    else if (name == "cylinder") out = create_cylinder(params);
    else if (name == "torus") out = create_torus(params);
    else if (name == "plane") out = create_plane_grid(params);
    else if (name == "terrain") out = create_terrain(params);
    else {
        if (error) *error = "unknown model '" + name + "'";
        return false;
    }
    return true;
}

} // namespace render
} // namespace neon
