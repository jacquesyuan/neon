// =============================================================================
// NEON Engine - asset inspection, import, cooking, and manifest management
// =============================================================================
#pragma once

#include "core/types.h"
#include "serialization/json.h"

#include <string>
#include <vector>

namespace neon {
namespace assets {

enum class AssetType { Unknown, Mesh, Texture, Audio, Scene, Font };

const char* to_string(AssetType type);
AssetType asset_type_from_string(const std::string& value);

struct AssetInfo {
    AssetType type = AssetType::Unknown;
    std::string format;
    u64 size_bytes = 0;

    // Image metadata.
    u32 width = 0;
    u32 height = 0;
    u32 channels = 0;

    // Mesh metadata.
    u32 vertex_count = 0;
    u32 triangle_count = 0;
    u32 mesh_count = 0;
    u32 scene_count = 0;
    u32 node_count = 0;
    u32 buffer_count = 0;
    u32 image_count = 0;

    // Audio metadata.
    u32 sample_rate = 0;
    u32 audio_channels = 0;
    u32 bits_per_sample = 0;
    u64 frame_count = 0;

    // Scene/font metadata.
    u32 entity_count = 0;
    u32 font_tables = 0;
    u32 units_per_em = 0;

    // Local source dependencies, resolved to normalized paths where possible.
    std::vector<std::string> dependencies;
};

struct AssetInspection {
    AssetInfo info;
    // Bytes written after the cooked metadata header. OBJ is packed into a
    // compact mesh; other currently supported formats retain their source bytes.
    std::vector<u8> payload;
};

struct AssetValidationResult {
    bool valid = false;
    std::string error;
    AssetInfo info;
};

struct AssetRecord {
    std::string source_path;
    std::string cooked_path;
    AssetInfo info;
    int64_t source_mtime_ns = 0;
    u64 source_size_bytes = 0;
};

// Throws std::runtime_error for missing, unsupported, or malformed assets.
AssetInspection inspect_asset(const std::string& path);
AssetValidationResult validate_asset(const std::string& path);
bool is_supported_extension(const std::string& path);

json::Value asset_info_to_json(const AssetInfo& info);
AssetInfo asset_info_from_json(const json::Value& value, std::string* error = nullptr);

// Writes a versioned NEON cooked container: magic, container version, asset
// type, metadata JSON length, metadata JSON, payload length, payload bytes.
AssetInfo write_cooked_asset(const std::string& source_path, const std::string& output_path);

class AssetLibrary {
public:
    explicit AssetLibrary(std::string root = ".");

    const std::string& root() const { return root_; }
    const std::vector<AssetRecord>& records() const { return records_; }
    void clear() { records_.clear(); }

    AssetRecord import_file(const std::string& source, const std::string& output_dir = {});
    AssetRecord cook_file(const std::string& source, const std::string& output_dir = {});

    // Manifest defaults to <root>/assets.manifest.json.
    bool save_manifest(const std::string& path = {}) const;
    bool load_manifest(const std::string& path = {}, std::string* error = nullptr);

private:
    std::string resolve(const std::string& path) const;
    std::string default_manifest_path() const;
    void upsert_record(const AssetRecord& record);

    std::string root_;
    std::vector<AssetRecord> records_;
};

} // namespace assets
} // namespace neon
