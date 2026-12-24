// =============================================================================
// NEON Engine - minimal self-contained PNG encoder (RGBA8, zlib stored deflate
// blocks). No third-party dependency: the format implementation is local, and
// round-trips are verified against the vendored stb_image decoder in tests.
// =============================================================================
#pragma once

#include "core/types.h"

#include <string>
#include <vector>

namespace neon {
namespace render {

// Encode an RGBA8 image (row-major, top scanline first, no row stride) as a
// valid PNG file. Returns false and fills *error for invalid input.
bool write_png_file(const std::string& path, u32 width, u32 height,
                    const std::vector<u8>& rgba_pixels, std::string* error = nullptr);

// In-memory PNG encoding (same pixel layout); used by tests and callers that
// stream bytes themselves.
std::vector<u8> encode_png(u32 width, u32 height, const std::vector<u8>& rgba_pixels,
                            std::string* error = nullptr);

} // namespace render
} // namespace neon
