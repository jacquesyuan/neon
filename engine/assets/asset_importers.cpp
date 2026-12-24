#include "assets/asset_pipeline.h"

#include "core/math/vec.h"
#include "core/platform/fs.h"
#include "render/glb_io.h"
#include "scene/scene.h"
#include "serialization/binary.h"
#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace neon {
namespace assets {
namespace {

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string trim(const std::string& value) {
    size_t first = 0;
    size_t last = value.size();
    while (first < last && std::isspace(static_cast<unsigned char>(value[first]))) ++first;
    while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1]))) --last;
    return value.substr(first, last - first);
}

std::vector<u8> read_bytes(const std::string& path) {
    std::vector<u8> bytes;
    if (!fs::read_file(path, bytes)) throw std::runtime_error("could not read asset: " + path);
    return bytes;
}

std::string bytes_to_string(const std::vector<u8>& bytes) {
    if (bytes.empty()) return {};
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

u16 read_le16(const std::vector<u8>& bytes, usize offset) {
    if (offset + 2 > bytes.size()) throw std::runtime_error("truncated asset data");
    return static_cast<u16>(bytes[offset]) |
           static_cast<u16>(static_cast<u16>(bytes[offset + 1]) << 8);
}

u32 read_le32(const std::vector<u8>& bytes, usize offset) {
    if (offset + 4 > bytes.size()) throw std::runtime_error("truncated asset data");
    u32 value = 0;
    for (int i = 0; i < 4; ++i) value |= static_cast<u32>(bytes[offset + i]) << (8 * i);
    return value;
}

bool bytes_are(const std::vector<u8>& bytes, usize offset, const char* text, usize size) {
    return offset + size <= bytes.size() && std::memcmp(bytes.data() + offset, text, size) == 0;
}

f32 parse_float(const std::string& text) {
    if (text.empty()) throw std::runtime_error("empty floating-point value in OBJ");
    errno = 0;
    char* end = nullptr;
    const float value = std::strtof(text.c_str(), &end);
    if (errno == ERANGE || end == text.c_str() || !end || *end != '\0' || !std::isfinite(value))
        throw std::runtime_error("invalid floating-point value in OBJ: " + text);
    return value;
}

int parse_int(const std::string& text) {
    if (text.empty()) throw std::runtime_error("empty index in OBJ face");
    errno = 0;
    char* end = nullptr;
    const long value = std::strtol(text.c_str(), &end, 10);
    if (errno == ERANGE || end == text.c_str() || !end || *end != '\0' ||
        value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
        throw std::runtime_error("invalid index in OBJ face: " + text);
    return static_cast<int>(value);
}

u32 resolve_obj_index(const std::string& text, usize count) {
    const int raw = parse_int(text);
    if (raw == 0) throw std::runtime_error("OBJ indices are one-based and cannot be zero");
    const i64 resolved = raw > 0 ? static_cast<i64>(raw) - 1 : static_cast<i64>(count) + raw;
    if (resolved < 0 || resolved >= static_cast<i64>(count))
        throw std::runtime_error("OBJ face index is out of range");
    return static_cast<u32>(resolved);
}

struct ObjVertexKey {
    std::array<u32, 8> values{};
    bool operator==(const ObjVertexKey& other) const { return values == other.values; }
};

struct ObjVertexKeyHash {
    usize operator()(const ObjVertexKey& key) const {
        usize hash = 1469598103934665603ULL;
        for (u32 value : key.values) {
            hash ^= value;
            hash *= 1099511628211ULL;
        }
        return hash;
    }
};

u32 float_bits(f32 value) {
    u32 bits = 0;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

struct ObjVertex {
    math::Vec3 position;
    math::Vec3 normal;
    math::Vec2 uv;
};

struct ObjMesh {
    std::vector<ObjVertex> vertices;
    std::vector<u32> indices;
};

ObjVertexKey make_obj_key(const math::Vec3& position, const math::Vec2& uv,
                          const math::Vec3& normal) {
    ObjVertexKey key;
    key.values[0] = float_bits(position.x);
    key.values[1] = float_bits(position.y);
    key.values[2] = float_bits(position.z);
    key.values[3] = float_bits(uv.x);
    key.values[4] = float_bits(uv.y);
    key.values[5] = float_bits(normal.x);
    key.values[6] = float_bits(normal.y);
    key.values[7] = float_bits(normal.z);
    return key;
}

ObjVertex parse_obj_face_vertex(const std::string& token,
                                const std::vector<math::Vec3>& positions,
                                const std::vector<math::Vec2>& uvs,
                                const std::vector<math::Vec3>& normals) {
    std::array<std::string, 3> parts;
    size_t start = 0;
    for (size_t part = 0; part < 3; ++part) {
        const size_t slash = token.find('/', start);
        if (part < 2) {
            if (slash == std::string::npos) {
                parts[part] = token.substr(start);
                start = token.size();
                for (size_t remaining = part + 1; remaining < 3; ++remaining) parts[remaining].clear();
                break;
            }
            parts[part] = token.substr(start, slash - start);
            start = slash + 1;
        } else {
            if (slash != std::string::npos) throw std::runtime_error("too many slashes in OBJ face");
            parts[part] = token.substr(start);
        }
    }

    ObjVertex vertex;
    vertex.position = positions[resolve_obj_index(parts[0], positions.size())];
    if (!parts[1].empty()) vertex.uv = uvs[resolve_obj_index(parts[1], uvs.size())];
    if (!parts[2].empty()) vertex.normal = normals[resolve_obj_index(parts[2], normals.size())];
    return vertex;
}

void parse_obj(const std::string& text, AssetInfo& info, const std::string& path,
               std::vector<u8>& cooked_payload) {
    std::vector<math::Vec3> positions;
    std::vector<math::Vec2> uvs;
    std::vector<math::Vec3> normals;
    std::unordered_map<ObjVertexKey, u32, ObjVertexKeyHash> unique_vertices;
    ObjMesh mesh;
    bool saw_normal = false;
    std::stringstream stream(text);
    std::string line;
    usize line_number = 0;

    auto add_vertex = [&](const ObjVertex& vertex) {
        const auto key = make_obj_key(vertex.position, vertex.uv, vertex.normal);
        const auto found = unique_vertices.find(key);
        if (found != unique_vertices.end()) return found->second;
        const u32 index = static_cast<u32>(mesh.vertices.size());
        mesh.vertices.push_back(vertex);
        unique_vertices.emplace(key, index);
        return index;
    };

    while (std::getline(stream, line)) {
        ++line_number;
        const auto comment = line.find('#');
        if (comment != std::string::npos) line.erase(comment);
        std::stringstream line_stream(line);
        std::string command;
        if (!(line_stream >> command)) continue;
        try {
            if (command == "v") {
                std::string x, y, z, w;
                if (!(line_stream >> x >> y >> z))
                    throw std::runtime_error("position requires three coordinates");
                math::Vec3 position(parse_float(x), parse_float(y), parse_float(z));
                if (line_stream >> w) {
                    const f32 divisor = parse_float(w);
                    if (divisor == 0.0f) throw std::runtime_error("OBJ position w cannot be zero");
                    position = position / divisor;
                }
                positions.push_back(position);
            } else if (command == "vt") {
                std::string u, v;
                if (!(line_stream >> u >> v)) throw std::runtime_error("texture coordinate requires two values");
                uvs.emplace_back(parse_float(u), parse_float(v));
            } else if (command == "vn") {
                std::string x, y, z;
                if (!(line_stream >> x >> y >> z)) throw std::runtime_error("normal requires three coordinates");
                normals.emplace_back(parse_float(x), parse_float(y), parse_float(z));
                saw_normal = true;
            } else if (command == "f") {
                std::vector<ObjVertex> face;
                std::string token;
                while (line_stream >> token) face.push_back(parse_obj_face_vertex(token, positions, uvs, normals));
                if (face.size() < 3) throw std::runtime_error("face requires at least three vertices");
                for (size_t i = 1; i + 1 < face.size(); ++i) {
                    mesh.indices.push_back(add_vertex(face[0]));
                    mesh.indices.push_back(add_vertex(face[i]));
                    mesh.indices.push_back(add_vertex(face[i + 1]));
                }
            } else if (command == "mtllib") {
                std::string dependency;
                std::getline(line_stream, dependency);
                dependency = trim(dependency);
                if (!dependency.empty()) {
                    const std::string base = fs::absolute(path);
                    const std::string resolved =
                        fs::absolute(fs::join(fs::dirname(base), dependency));
                    if (std::find(info.dependencies.begin(), info.dependencies.end(), resolved) ==
                        info.dependencies.end())
                        info.dependencies.push_back(resolved);
                }
            }
        } catch (const std::exception& exception) {
            throw std::runtime_error("OBJ line " + std::to_string(line_number) + ": " + exception.what());
        }
    }

    if (positions.empty() || mesh.indices.empty())
        throw std::runtime_error("OBJ contains no renderable triangles");

    // Generate smooth normals when the source has no normal records. This is a
    // real computed attribute, not a placeholder normal.
    if (!saw_normal) {
        std::vector<math::Vec3> accumulated(mesh.vertices.size(), math::Vec3(0.0f, 0.0f, 0.0f));
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const auto& a = mesh.vertices[mesh.indices[i]].position;
            const auto& b = mesh.vertices[mesh.indices[i + 1]].position;
            const auto& c = mesh.vertices[mesh.indices[i + 2]].position;
            const auto face_normal = math::cross(b - a, c - a);
            for (size_t j = 0; j < 3; ++j)
                accumulated[mesh.indices[i + j]] = accumulated[mesh.indices[i + j]] + face_normal;
        }
        for (size_t i = 0; i < mesh.vertices.size(); ++i) {
            mesh.vertices[i].normal = accumulated[i].normalized();
        }
    }

    info.vertex_count = static_cast<u32>(mesh.vertices.size());
    info.triangle_count = static_cast<u32>(mesh.indices.size() / 3);

    binary::ByteWriter payload;
    payload.write_u32(info.vertex_count);
    payload.write_u32(info.triangle_count);
    for (const auto& vertex : mesh.vertices) {
        payload.write_f32(vertex.position.x);
        payload.write_f32(vertex.position.y);
        payload.write_f32(vertex.position.z);
        payload.write_f32(vertex.normal.x);
        payload.write_f32(vertex.normal.y);
        payload.write_f32(vertex.normal.z);
        payload.write_f32(vertex.uv.x);
        payload.write_f32(vertex.uv.y);
    }
    for (u32 index : mesh.indices) payload.write_u32(index);
    cooked_payload = payload.take();
}

AssetInfo base_info(const std::string& /*path*/, AssetType type, const std::string& format,
                    const std::vector<u8>& bytes) {
    AssetInfo info;
    info.type = type;
    info.format = format;
    info.size_bytes = bytes.size();
    return info;
}

void require_local_dependencies(const AssetInfo& info) {
    for (const auto& dependency : info.dependencies) {
        if (!fs::is_file(dependency))
            throw std::runtime_error("missing asset dependency: " + dependency);
    }
}

void inspect_gltf_value(const json::Value& root, AssetInfo& info, const std::string& path) {
    if (!root.is_object()) throw std::runtime_error("glTF root must be an object");
    const auto& asset = root["asset"];
    if (!asset.is_object() || !asset["version"].is_string())
        throw std::runtime_error("glTF asset.version is required");

    auto array_size = [&](const char* key) -> u32 {
        const auto& value = root[key];
        if (value.is_null()) return 0;
        if (!value.is_array()) throw std::runtime_error(std::string("glTF ") + key + " must be an array");
        if (value.size() > std::numeric_limits<u32>::max())
            throw std::runtime_error(std::string("glTF ") + key + " is too large");
        return static_cast<u32>(value.size());
    };
    info.mesh_count = array_size("meshes");
    info.scene_count = array_size("scenes");
    info.node_count = array_size("nodes");
    info.buffer_count = array_size("buffers");
    info.image_count = array_size("images");

    for (const char* key : {"buffers", "images"}) {
        const auto& array = root[key];
        if (!array.is_array()) continue;
        for (size_t i = 0; i < array.size(); ++i) {
            const auto& entry = array[i];
            if (!entry.is_object()) continue;
            const std::string uri = entry["uri"].as_string();
            if (uri.empty() || uri.rfind("data:", 0) == 0 || uri.rfind("http://", 0) == 0 ||
                uri.rfind("https://", 0) == 0)
                continue;
            const std::string base = fs::absolute(path);
            const std::string resolved =
                fs::absolute(fs::join(fs::dirname(base), uri));
            if (std::find(info.dependencies.begin(), info.dependencies.end(), resolved) ==
                info.dependencies.end())
                info.dependencies.push_back(resolved);
        }
    }
    require_local_dependencies(info);
}

AssetInspection inspect_gltf(const std::string& path, const std::vector<u8>& bytes) {
    const std::string text = bytes_to_string(bytes);
    std::string error;
    const auto root = json::parse(text, &error);
    if (!error.empty()) throw std::runtime_error("glTF JSON: " + error);
    AssetInspection result;
    result.info = base_info(path, AssetType::Mesh, "gltf", bytes);
    inspect_gltf_value(root, result.info, path);
    result.payload = bytes;
    return result;
}

AssetInspection inspect_glb(const std::string& path, const std::vector<u8>& bytes) {
    if (bytes.size() < 20 || !bytes_are(bytes, 0, "glTF", 4))
        throw std::runtime_error("invalid GLB magic");
    if (read_le32(bytes, 4) != 2) throw std::runtime_error("only GLB version 2 is supported");
    if (read_le32(bytes, 8) != bytes.size()) throw std::runtime_error("GLB length does not match file size");

    usize offset = 12;
    bool found_json = false;
    json::Value root;
    while (offset < bytes.size()) {
        if (offset + 8 > bytes.size()) throw std::runtime_error("truncated GLB chunk header");
        const u32 chunk_size = read_le32(bytes, offset);
        const u32 chunk_type = read_le32(bytes, offset + 4);
        offset += 8;
        if (chunk_size > bytes.size() - offset) throw std::runtime_error("truncated GLB chunk");
        if (!found_json) {
            if (chunk_type != 0x4E4F534Au) throw std::runtime_error("GLB first chunk must be JSON");
            const std::string text = chunk_size == 0 ? std::string() : std::string(reinterpret_cast<const char*>(bytes.data() + offset), chunk_size);
            std::string error;
            root = json::parse(text, &error);
            if (!error.empty()) throw std::runtime_error("GLB JSON: " + error);
            found_json = true;
        }
        offset += chunk_size;
    }
    if (!found_json) throw std::runtime_error("GLB has no JSON chunk");

    AssetInspection result;
    result.info = base_info(path, AssetType::Mesh, "glb", bytes);
    inspect_gltf_value(root, result.info, path);
    // Decode real geometry so validation checks accessors, indices and transforms
    // and reports actual vertex/triangle counts instead of zeros.
    render::GlbDocument decoded;
    std::string decode_error;
    if (!render::decode_glb(bytes, decoded, &decode_error, fs::dirname(fs::absolute(path))))
        throw std::runtime_error("GLB geometry: " + decode_error);
    result.info.vertex_count = decoded.vertex_count;
    result.info.triangle_count = decoded.triangle_count;
    result.info.mesh_count = std::max(result.info.mesh_count, static_cast<u32>(decoded.meshes.size()));
    result.info.node_count = std::max(result.info.node_count, decoded.node_count);
    result.info.image_count = std::max(result.info.image_count, decoded.image_count);
    result.payload = bytes;
    return result;
}

AssetInspection inspect_image(const std::string& path, const std::vector<u8>& bytes,
                              const std::string& extension) {
    int width = 0;
    int height = 0;
    int channels = 0;
    if (!stbi_info(path.c_str(), &width, &height, &channels)) {
        const char* reason = stbi_failure_reason();
        throw std::runtime_error("image header validation failed: " +
                                 std::string(reason ? reason : "unknown error"));
    }
    if (width <= 0 || height <= 0 || channels <= 0) throw std::runtime_error("invalid image dimensions");
    const usize pixel_count = static_cast<usize>(width) * static_cast<usize>(height);
    if (pixel_count > std::numeric_limits<usize>::max() / static_cast<usize>(channels) ||
        pixel_count * static_cast<usize>(channels) > 2ULL * 1024 * 1024 * 1024)
        throw std::runtime_error("image is too large to validate safely");

    stbi_uc* pixels = stbi_load(path.c_str(), &width, &height, &channels, 0);
    if (!pixels) {
        const char* reason = stbi_failure_reason();
        throw std::runtime_error("image decode failed: " + std::string(reason ? reason : "unknown error"));
    }
    stbi_image_free(pixels);

    AssetInspection result;
    result.info = base_info(path, AssetType::Texture, extension, bytes);
    result.info.width = static_cast<u32>(width);
    result.info.height = static_cast<u32>(height);
    result.info.channels = static_cast<u32>(channels);
    result.payload = bytes;
    return result;
}

AssetInspection inspect_wav(const std::string& path, const std::vector<u8>& bytes) {
    if (bytes.size() < 12 || !bytes_are(bytes, 0, "RIFF", 4) || !bytes_are(bytes, 8, "WAVE", 4))
        throw std::runtime_error("invalid RIFF/WAVE header");
    const u64 riff_end = static_cast<u64>(read_le32(bytes, 4)) + 8;
    if (riff_end > bytes.size() || riff_end < 12) throw std::runtime_error("invalid WAV RIFF length");
    const usize end = static_cast<usize>(riff_end);

    bool found_format = false;
    bool found_data = false;
    u16 format = 0;
    u16 channels = 0;
    u32 sample_rate = 0;
    u16 block_align = 0;
    u16 bits = 0;
    usize data_offset = 0;
    usize data_size = 0;
    usize offset = 12;
    while (offset + 8 <= end) {
        const u32 chunk_size = read_le32(bytes, offset + 4);
        offset += 8;
        if (chunk_size > end - offset) throw std::runtime_error("truncated WAV chunk");
        if (bytes_are(bytes, offset - 8, "fmt ", 4)) {
            if (chunk_size < 16) throw std::runtime_error("WAV fmt chunk is too short");
            format = read_le16(bytes, offset);
            channels = read_le16(bytes, offset + 2);
            sample_rate = read_le32(bytes, offset + 4);
            block_align = read_le16(bytes, offset + 12);
            bits = read_le16(bytes, offset + 14);
            found_format = true;
        } else if (bytes_are(bytes, offset - 8, "data", 4)) {
            data_offset = offset;
            data_size = chunk_size;
            found_data = true;
        }
        offset += chunk_size;
        if (chunk_size & 1) {
            if (offset >= end) throw std::runtime_error("missing WAV chunk padding");
            ++offset;
        }
    }
    if (!found_format || !found_data) throw std::runtime_error("WAV requires fmt and data chunks");
    if (format != 1 && format != 3) throw std::runtime_error("only PCM and IEEE-float WAV are supported");
    if (channels == 0 || sample_rate == 0) throw std::runtime_error("invalid WAV channel count or sample rate");
    const bool valid_pcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
    const bool valid_float = format == 3 && (bits == 32 || bits == 64);
    if (!valid_pcm && !valid_float) throw std::runtime_error("unsupported WAV sample format");
    const usize expected_align = static_cast<usize>(channels) * ((bits + 7) / 8);
    if (block_align != expected_align || data_size % block_align != 0)
        throw std::runtime_error("invalid WAV block alignment or data size");
    (void)data_offset;

    AssetInspection result;
    result.info = base_info(path, AssetType::Audio, "wav", bytes);
    result.info.sample_rate = sample_rate;
    result.info.audio_channels = channels;
    result.info.bits_per_sample = bits;
    result.info.frame_count = data_size / block_align;
    result.payload = bytes;
    return result;
}

AssetInspection inspect_font(const std::string& path, const std::vector<u8>& bytes) {
    if (bytes.size() < 12) throw std::runtime_error("font header is truncated");
    const u32 tag = read_le32(bytes, 0);
    if (tag != 0x00010000u && !bytes_are(bytes, 0, "OTTO", 4) &&
        !bytes_are(bytes, 0, "true", 4) && !bytes_are(bytes, 0, "ttcf", 4))
        throw std::runtime_error("unsupported font signature");
    const u16 tables = read_le16(bytes, 4);
    if (tables == 0 || 12 + static_cast<usize>(tables) * 16 > bytes.size())
        throw std::runtime_error("font table directory is truncated");
    usize head_offset = 0;
    for (u16 i = 0; i < tables; ++i) {
        const usize record = 12 + static_cast<usize>(i) * 16;
        if (bytes_are(bytes, record, "head", 4)) {
            head_offset = read_le32(bytes, record + 8);
            const u32 length = read_le32(bytes, record + 12);
            if (head_offset > bytes.size() || length < 20 || length > bytes.size() - head_offset)
                throw std::runtime_error("font head table is invalid");
            break;
        }
    }
    if (head_offset == 0) throw std::runtime_error("font has no head table");

    AssetInspection result;
    result.info = base_info(path, AssetType::Font, "font", bytes);
    result.info.font_tables = tables;
    result.info.units_per_em = read_le16(bytes, head_offset + 18);
    if (result.info.units_per_em == 0) throw std::runtime_error("font unitsPerEm cannot be zero");
    result.payload = bytes;
    return result;
}

AssetInspection inspect_scene_json(const std::string& path, const std::vector<u8>& bytes) {
    const std::string text = bytes_to_string(bytes);
    std::string error;
    const auto root = json::parse(text, &error);
    if (!error.empty()) throw std::runtime_error("scene JSON: " + error);
    if (root["format"].as_string() != "neon.scene")
        throw std::runtime_error("unsupported asset format: .json (expected a NEON scene)");
    scene::Scene scene_value;
    if (!scene_value.load_json(root, &error)) throw std::runtime_error(error);
    std::vector<std::string> errors;
    if (!scene_value.validate(&errors))
        throw std::runtime_error("invalid scene: " + (errors.empty() ? std::string("validation failed") : errors[0]));

    AssetInspection result;
    result.info = base_info(path, AssetType::Scene, "scene.json", bytes);
    result.info.entity_count = static_cast<u32>(scene_value.entity_count());
    result.payload = bytes;
    return result;
}

} // namespace

const char* to_string(AssetType type) {
    switch (type) {
        case AssetType::Mesh: return "mesh";
        case AssetType::Texture: return "texture";
        case AssetType::Audio: return "audio";
        case AssetType::Scene: return "scene";
        case AssetType::Font: return "font";
        case AssetType::Unknown: return "unknown";
    }
    return "unknown";
}

AssetType asset_type_from_string(const std::string& value) {
    if (value == "mesh") return AssetType::Mesh;
    if (value == "texture") return AssetType::Texture;
    if (value == "audio") return AssetType::Audio;
    if (value == "scene") return AssetType::Scene;
    if (value == "font") return AssetType::Font;
    return AssetType::Unknown;
}

bool is_supported_extension(const std::string& path) {
    const std::string extension = lower(fs::ext(path));
    return extension == ".obj" || extension == ".gltf" || extension == ".glb" ||
           extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
           extension == ".hdr" || extension == ".wav" || extension == ".ttf" ||
           extension == ".otf" || extension == ".json";
}

AssetInspection inspect_asset(const std::string& path) {
    if (path.empty()) throw std::runtime_error("asset path cannot be empty");
    const std::string absolute_path = fs::absolute(path);
    const fs::FileStat stat = fs::stat(absolute_path);
    if (!stat.exists || stat.is_dir) throw std::runtime_error("asset is not a file: " + absolute_path);
    const std::string extension = lower(fs::ext(absolute_path));
    const auto bytes = read_bytes(absolute_path);

    if (extension == ".obj") {
        AssetInspection result;
        result.info = base_info(absolute_path, AssetType::Mesh, "obj", bytes);
        const std::string text = bytes_to_string(bytes);
        parse_obj(text, result.info, absolute_path, result.payload);
        require_local_dependencies(result.info);
        return result;
    }
    if (extension == ".gltf") return inspect_gltf(absolute_path, bytes);
    if (extension == ".glb") return inspect_glb(absolute_path, bytes);
    if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".hdr")
        return inspect_image(absolute_path, bytes, extension);
    if (extension == ".wav") return inspect_wav(absolute_path, bytes);
    if (extension == ".ttf" || extension == ".otf") return inspect_font(absolute_path, bytes);
    if (extension == ".json") return inspect_scene_json(absolute_path, bytes);
    throw std::runtime_error("unsupported asset format: " + extension);
}

AssetValidationResult validate_asset(const std::string& path) {
    AssetValidationResult result;
    try {
        const auto inspection = inspect_asset(path);
        result.valid = true;
        result.info = inspection.info;
    } catch (const std::exception& exception) {
        result.error = exception.what();
    }
    return result;
}

} // namespace assets
} // namespace neon
