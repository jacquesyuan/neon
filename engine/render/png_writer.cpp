// =============================================================================
// NEON Engine - PNG encoder implementation (zlib stream with stored deflate
// blocks, per-chunk CRC32, Adler32 over the raw image data)
// =============================================================================
#include "render/png_writer.h"

#include "core/platform/fs.h"

#include <cstdio>
#include <cstring>

namespace neon {
namespace render {

namespace {

// ---- CRC32 (PNG polynomial) ------------------------------------------------------

struct Crc32Table {
    u32 table[256];

    Crc32Table() {
        for (u32 n = 0; n < 256; ++n) {
            u32 c = n;
            for (u32 k = 0; k < 8; ++k)
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[n] = c;
        }
    }
};

u32 crc32(const Crc32Table& crc, const u8* data, usize length) {
    u32 c = 0xFFFFFFFFu;
    for (usize i = 0; i < length; ++i)
        c = crc.table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

u32 crc32(const Crc32Table& crc, const std::vector<u8>& data) {
    return crc32(crc, data.data(), data.size());
}

// ---- Adler32 (zlib checksum) ------------------------------------------------------

u32 adler32(const u8* data, usize length) {
    u32 a = 1, b = 0;
    for (usize i = 0; i < length; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

// ---- Big-endian helpers ---------------------------------------------------------------

void push_u32_be(std::vector<u8>& out, u32 value) {
    out.push_back(static_cast<u8>(value >> 24));
    out.push_back(static_cast<u8>(value >> 16));
    out.push_back(static_cast<u8>(value >> 8));
    out.push_back(static_cast<u8>(value));
}

// Append a PNG chunk: length + type + data + CRC32(type + data).
void push_chunk(std::vector<u8>& out, const char* type, const std::vector<u8>& data,
                const Crc32Table& crc) {
    push_u32_be(out, static_cast<u32>(data.size()));
    std::vector<u8> type_and_data;
    type_and_data.reserve(4 + data.size());
    for (usize i = 0; i < 4; ++i) type_and_data.push_back(static_cast<u8>(type[i]));
    type_and_data.insert(type_and_data.end(), data.begin(), data.end());
    out.insert(out.end(), type_and_data.begin(), type_and_data.end());
    push_u32_be(out, crc32(crc, type_and_data));
}

} // namespace

std::vector<u8> encode_png(u32 width, u32 height, const std::vector<u8>& rgba_pixels,
                           std::string* error) {
    if (width == 0 || height == 0) {
        if (error) *error = "png encoding requires non-zero dimensions";
        return {};
    }
    if (rgba_pixels.size() != static_cast<usize>(width) * height * 4) {
        if (error) *error = "pixel buffer size does not match width x height x 4";
        return {};
    }

    const Crc32Table crc;

    std::vector<u8> png;
    static const u8 signature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    png.insert(png.end(), signature, signature + 8);

    // IHDR: width, height, bit depth 8, color type 6 (RGBA), deflate, adaptive
    // filtering, no interlace.
    std::vector<u8> ihdr;
    push_u32_be(ihdr, width);
    push_u32_be(ihdr, height);
    ihdr.push_back(8);
    ihdr.push_back(6);
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    push_chunk(png, "IHDR", ihdr, crc);

    // Raw scanlines: each row is prefixed by filter byte 0 (None).
    std::vector<u8> raw;
    raw.reserve((static_cast<usize>(width) * 4 + 1) * height);
    for (u32 row = 0; row < height; ++row) {
        raw.push_back(0);
        const usize offset = static_cast<usize>(row) * width * 4;
        raw.insert(raw.end(), rgba_pixels.begin() + static_cast<std::ptrdiff_t>(offset),
                   rgba_pixels.begin() + static_cast<std::ptrdiff_t>(offset + width * 4));
    }

    // zlib stream: header (deflate, no dict, fast level) + stored deflate
    // blocks + Adler32 of the raw bytes. Stored blocks keep this dependency-free.
    std::vector<u8> idat;
    idat.push_back(0x08); // CMF: deflate, 32K window
    idat.push_back(0x1D); // FLG: no dict, level fastest (valid, no checksum bits)
    usize cursor = 0;
    while (cursor < raw.size()) {
        const usize block_length = std::min<usize>(raw.size() - cursor, 65535);
        const bool final_block = cursor + block_length >= raw.size();
        idat.push_back(final_block ? 1 : 0); // BFINAL + BTYPE 00 (stored)
        const u16 length = static_cast<u16>(block_length);
        idat.push_back(static_cast<u8>(length & 0xFF));
        idat.push_back(static_cast<u8>(length >> 8));
        const u16 nlength = static_cast<u16>(~length);
        idat.push_back(static_cast<u8>(nlength & 0xFF));
        idat.push_back(static_cast<u8>(nlength >> 8));
        idat.insert(idat.end(), raw.begin() + static_cast<std::ptrdiff_t>(cursor),
                    raw.begin() + static_cast<std::ptrdiff_t>(cursor + block_length));
        cursor += block_length;
    }
    push_u32_be(idat, adler32(raw.data(), raw.size()));
    push_chunk(png, "IDAT", idat, crc);

    std::vector<u8> iend; // empty payload
    push_chunk(png, "IEND", iend, crc);
    return png;
}

bool write_png_file(const std::string& path, u32 width, u32 height,
                    const std::vector<u8>& rgba_pixels, std::string* error) {
    const std::vector<u8> png = encode_png(width, height, rgba_pixels, error);
    if (png.empty()) {
        if (error && error->empty()) *error = "png encoding produced no bytes";
        return false;
    }
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) {
        if (error) *error = "cannot open output file: " + path;
        return false;
    }
    const usize written = std::fwrite(png.data(), 1, png.size(), file);
    const bool ok = written == png.size();
    std::fclose(file);
    if (!ok && error) *error = "short write to " + path;
    return ok;
}

} // namespace render
} // namespace neon
