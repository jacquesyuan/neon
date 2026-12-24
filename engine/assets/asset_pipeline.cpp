#include "assets/asset_pipeline.h"

#include "core/platform/fs.h"
#include "serialization/binary.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <utility>

namespace neon {
namespace assets {
namespace {

json::Value u64_string(u64 value) {
    return json::Value(std::to_string(value));
}

json::Value i64_string(i64 value) {
    return json::Value(std::to_string(value));
}

json::Value u32_number(u32 value) {
    return json::Value(static_cast<double>(value));
}

bool is_absolute_path(const std::string& path) {
    return !path.empty() && (path[0] == '/' || path[0] == '\\' ||
           (path.size() > 1 && path[1] == ':'));
}

u64 parse_u64(const json::Value& value, const std::string& field) {
    if (value.is_string()) {
        const std::string text = value.as_string();
        if (text.empty()) throw std::runtime_error(field + " cannot be empty");
        errno = 0;
        char* end = nullptr;
        const unsigned long long parsed = std::strtoull(text.c_str(), &end, 10);
        if (errno == ERANGE || end == text.c_str() || !end || *end != '\0')
            throw std::runtime_error("invalid " + field);
        return static_cast<u64>(parsed);
    }
    constexpr double upper_exclusive = 18446744073709551616.0; // 2^64
    if (!value.is_number() || !std::isfinite(value.as_number()) || value.as_number() < 0.0 ||
        value.as_number() >= upper_exclusive || std::floor(value.as_number()) != value.as_number())
        throw std::runtime_error("invalid " + field);
    return static_cast<u64>(value.as_number());
}

i64 parse_i64(const json::Value& value, const std::string& field) {
    if (value.is_string()) {
        const std::string text = value.as_string();
        if (text.empty()) throw std::runtime_error(field + " cannot be empty");
        errno = 0;
        char* end = nullptr;
        const long long parsed = std::strtoll(text.c_str(), &end, 10);
        if (errno == ERANGE || end == text.c_str() || !end || *end != '\0')
            throw std::runtime_error("invalid " + field);
        return static_cast<i64>(parsed);
    }
    if (!value.is_number() || !std::isfinite(value.as_number()) ||
        value.as_number() < static_cast<double>(std::numeric_limits<i64>::min()) ||
        value.as_number() >= 9223372036854775808.0)
        throw std::runtime_error("invalid " + field);
    return static_cast<i64>(value.as_number());
}

u32 optional_u32(const json::Value& object, const char* key) {
    const auto& value = object[key];
    if (value.is_null()) return 0;
    if (!value.is_number() || !std::isfinite(value.as_number()) || value.as_number() < 0.0 ||
        value.as_number() > static_cast<double>(std::numeric_limits<u32>::max()) ||
        std::floor(value.as_number()) != value.as_number())
        throw std::runtime_error(std::string("invalid metadata field: ") + key);
    return static_cast<u32>(value.as_number());
}

json::Value record_to_json(const AssetRecord& record) {
    json::Value root(json::Type::Object);
    root["source_path"] = json::Value(record.source_path);
    root["cooked_path"] = json::Value(record.cooked_path);
    root["source_mtime_ns"] = i64_string(record.source_mtime_ns);
    root["source_size_bytes"] = u64_string(record.source_size_bytes);
    root["info"] = asset_info_to_json(record.info);
    return root;
}

AssetRecord record_from_json(const json::Value& value) {
    if (!value.is_object()) throw std::runtime_error("asset manifest entry must be an object");
    if (!value["source_path"].is_string() || !value["cooked_path"].is_string() ||
        !value["info"].is_object())
        throw std::runtime_error("asset manifest entry is missing required fields");
    AssetRecord record;
    record.source_path = value["source_path"].as_string();
    record.cooked_path = value["cooked_path"].as_string();
    if (record.source_path.empty() || record.cooked_path.empty())
        throw std::runtime_error("asset manifest paths cannot be empty");
    record.source_mtime_ns = parse_i64(value["source_mtime_ns"], "source_mtime_ns");
    record.source_size_bytes = parse_u64(value["source_size_bytes"], "source_size_bytes");
    std::string error;
    record.info = asset_info_from_json(value["info"], &error);
    if (!error.empty()) throw std::runtime_error(error);
    return record;
}

std::string temp_path_for(const std::string& path) {
    return path + ".tmp";
}

bool path_within(const std::string& path, const std::string& directory, std::string& relative) {
    const std::string normalized_path = fs::normalize(path);
    std::string normalized_directory = fs::normalize(directory);
    if (normalized_path == normalized_directory) {
        relative.clear();
        relative.push_back('.');
        return true;
    }
    if (normalized_directory.empty() || normalized_directory.back() != '/') normalized_directory += '/';
    if (normalized_path.rfind(normalized_directory, 0) != 0) return false;
    relative.assign(normalized_path, normalized_directory.size(), std::string::npos);
    return !relative.empty();
}

u64 path_hash(const std::string& path) {
    u64 hash = 1469598103934665603ULL;
    for (unsigned char c : path) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string external_source_name(const std::string& path) {
    const std::string hash = std::to_string(path_hash(path));
    return fs::basename(path) + "." + hash;
}

} // namespace

json::Value asset_info_to_json(const AssetInfo& info) {
    json::Value root(json::Type::Object);
    root["type"] = json::Value(to_string(info.type));
    root["format"] = json::Value(info.format);
    root["size_bytes"] = u64_string(info.size_bytes);
    root["width"] = u32_number(info.width);
    root["height"] = u32_number(info.height);
    root["channels"] = u32_number(info.channels);
    root["vertex_count"] = u32_number(info.vertex_count);
    root["triangle_count"] = u32_number(info.triangle_count);
    root["mesh_count"] = u32_number(info.mesh_count);
    root["scene_count"] = u32_number(info.scene_count);
    root["node_count"] = u32_number(info.node_count);
    root["buffer_count"] = u32_number(info.buffer_count);
    root["image_count"] = u32_number(info.image_count);
    root["sample_rate"] = u32_number(info.sample_rate);
    root["audio_channels"] = u32_number(info.audio_channels);
    root["bits_per_sample"] = u32_number(info.bits_per_sample);
    root["frame_count"] = u64_string(info.frame_count);
    root["entity_count"] = u32_number(info.entity_count);
    root["font_tables"] = u32_number(info.font_tables);
    root["units_per_em"] = u32_number(info.units_per_em);
    json::Value dependencies(json::Type::Array);
    for (const auto& dependency : info.dependencies) dependencies.push_back(json::Value(dependency));
    root["dependencies"] = std::move(dependencies);
    return root;
}

AssetInfo asset_info_from_json(const json::Value& value, std::string* error) {
    if (error) error->clear();
    try {
        if (!value.is_object()) throw std::runtime_error("asset metadata must be an object");
        if (!value["type"].is_string() || !value["format"].is_string() ||
            value["size_bytes"].is_null())
            throw std::runtime_error("asset metadata is missing required fields");
        AssetInfo info;
        info.type = asset_type_from_string(value["type"].as_string());
        if (info.type == AssetType::Unknown) throw std::runtime_error("unknown asset type");
        info.format = value["format"].as_string();
        info.size_bytes = parse_u64(value["size_bytes"], "size_bytes");
        info.width = optional_u32(value, "width");
        info.height = optional_u32(value, "height");
        info.channels = optional_u32(value, "channels");
        info.vertex_count = optional_u32(value, "vertex_count");
        info.triangle_count = optional_u32(value, "triangle_count");
        info.mesh_count = optional_u32(value, "mesh_count");
        info.scene_count = optional_u32(value, "scene_count");
        info.node_count = optional_u32(value, "node_count");
        info.buffer_count = optional_u32(value, "buffer_count");
        info.image_count = optional_u32(value, "image_count");
        info.sample_rate = optional_u32(value, "sample_rate");
        info.audio_channels = optional_u32(value, "audio_channels");
        info.bits_per_sample = optional_u32(value, "bits_per_sample");
        info.frame_count = value["frame_count"].is_null() ? 0 : parse_u64(value["frame_count"], "frame_count");
        info.entity_count = optional_u32(value, "entity_count");
        info.font_tables = optional_u32(value, "font_tables");
        info.units_per_em = optional_u32(value, "units_per_em");
        const auto& dependencies = value["dependencies"];
        if (!dependencies.is_null()) {
            if (!dependencies.is_array()) throw std::runtime_error("dependencies must be an array");
            for (size_t i = 0; i < dependencies.size(); ++i) {
                if (!dependencies[i].is_string()) throw std::runtime_error("dependency must be a string");
                info.dependencies.push_back(dependencies[i].as_string());
            }
        }
        return info;
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return AssetInfo{};
    }
}

AssetInfo write_cooked_asset(const std::string& source_path, const std::string& output_path) {
    const auto inspection = inspect_asset(source_path);
    const std::string metadata = json::stringify(asset_info_to_json(inspection.info));
    binary::ByteWriter writer;
    writer.write_u8('N');
    writer.write_u8('E');
    writer.write_u8('O');
    writer.write_u8('N');
    writer.write_u32(1); // cooked container version
    writer.write_u32(static_cast<u32>(inspection.info.type));
    writer.write_string(metadata);
    writer.write_u64(inspection.payload.size());
    writer.write_bytes(inspection.payload.data(), inspection.payload.size());

    if (!fs::make_dirs(fs::dirname(output_path)))
        throw std::runtime_error("could not create cooked asset directory");
    const std::string temporary = temp_path_for(output_path);
    if (!fs::write_file(temporary, writer.data())) {
        fs::remove(temporary);
        throw std::runtime_error("could not write cooked asset: " + temporary);
    }
    if (std::rename(temporary.c_str(), output_path.c_str()) != 0) {
        // Windows does not replace an existing destination with rename().
        if (fs::exists(output_path) && fs::remove(output_path) &&
            std::rename(temporary.c_str(), output_path.c_str()) == 0)
            return inspection.info;
        fs::remove(temporary);
        throw std::runtime_error("could not finalize cooked asset: " + output_path);
    }
    return inspection.info;
}

AssetLibrary::AssetLibrary(std::string root) : root_(fs::absolute(root.empty() ? "." : root)) {}

std::string AssetLibrary::resolve(const std::string& path) const {
    if (path.empty()) return root_;
    return is_absolute_path(path) ? fs::normalize(path) : fs::absolute(fs::join(root_, path));
}

std::string AssetLibrary::default_manifest_path() const {
    return fs::join(root_, "assets.manifest.json");
}

void AssetLibrary::upsert_record(const AssetRecord& record) {
    for (auto& existing : records_) {
        if (existing.source_path == record.source_path) {
            existing = record;
            return;
        }
    }
    records_.push_back(record);
}

AssetRecord AssetLibrary::import_file(const std::string& source, const std::string& output_dir) {
    const std::string source_path = resolve(source);
    auto inspection = inspect_asset(source_path);
    const fs::FileStat source_stat = fs::stat(source_path);
    const std::string destination_dir = output_dir.empty() ? resolve("imported") : resolve(output_dir);
    if (!fs::make_dirs(destination_dir)) throw std::runtime_error("could not create import directory");
    std::string source_relative;
    const bool source_in_root = path_within(source_path, root_, source_relative);
    const std::string destination = source_in_root
        ? fs::join(destination_dir, source_relative)
        : fs::join(fs::join(destination_dir, external_source_name(source_path)), fs::basename(source_path));
    if (fs::absolute(source_path) != fs::absolute(destination) &&
        !fs::copy_file(source_path, destination))
        throw std::runtime_error("could not import asset: " + source_path);

    AssetInfo imported_info = inspection.info;
    imported_info.dependencies.clear();
    for (const auto& dependency : inspection.info.dependencies) {
        if (!fs::is_file(dependency)) throw std::runtime_error("missing asset dependency: " + dependency);
        std::string dependency_relative;
        if (!path_within(dependency, fs::dirname(source_path), dependency_relative) ||
            dependency_relative == ".")
            throw std::runtime_error("import requires dependencies inside the source directory: " + dependency);
        const std::string dependency_destination =
            fs::join(fs::dirname(destination), dependency_relative);
        if (fs::absolute(dependency) != fs::absolute(dependency_destination) &&
            !fs::copy_file(dependency, dependency_destination))
            throw std::runtime_error("could not import asset dependency: " + dependency);
        imported_info.dependencies.push_back(dependency_destination);
    }

    AssetRecord record;
    record.source_path = source_path;
    record.cooked_path = destination;
    record.info = std::move(imported_info);
    record.source_mtime_ns = source_stat.mtime_ns;
    record.source_size_bytes = source_stat.size > 0 ? static_cast<u64>(source_stat.size) : 0;
    upsert_record(record);
    return record;
}

AssetRecord AssetLibrary::cook_file(const std::string& source, const std::string& output_dir) {
    const std::string source_path = resolve(source);
    const fs::FileStat source_stat = fs::stat(source_path);
    const u64 source_size = source_stat.size > 0 ? static_cast<u64>(source_stat.size) : 0;
    const std::string destination_dir = output_dir.empty() ? resolve("cooked") : resolve(output_dir);
    std::string source_relative;
    const std::string destination = path_within(source_path, root_, source_relative)
        ? fs::join(destination_dir, source_relative + ".neonasset")
        : fs::join(destination_dir, external_source_name(source_path) + ".neonasset");

    for (const auto& existing : records_) {
        if (existing.source_path == source_path && existing.cooked_path == destination &&
            existing.source_mtime_ns == source_stat.mtime_ns &&
            existing.source_size_bytes == source_size && fs::is_file(destination))
            return existing;
    }

    AssetRecord record;
    record.source_path = source_path;
    record.cooked_path = destination;
    record.info = write_cooked_asset(source_path, destination);
    record.source_mtime_ns = source_stat.mtime_ns;
    record.source_size_bytes = source_size;
    upsert_record(record);
    return record;
}

bool AssetLibrary::save_manifest(const std::string& path) const {
    json::Value root(json::Type::Object);
    root["format"] = json::Value("neon.assets");
    root["version"] = json::Value(1);
    json::Value assets(json::Type::Array);
    for (const auto& record : records_) assets.push_back(record_to_json(record));
    root["assets"] = std::move(assets);
    return fs::write_file(path.empty() ? default_manifest_path() : resolve(path),
                          json::stringify(root, 2));
}

bool AssetLibrary::load_manifest(const std::string& path, std::string* error) {
    if (error) error->clear();
    const std::string manifest_path = path.empty() ? default_manifest_path() : resolve(path);
    std::string contents;
    if (!fs::read_file(manifest_path, contents)) {
        if (error) *error = "could not read asset manifest: " + manifest_path;
        return false;
    }
    std::string parse_error;
    const auto root = json::parse(contents, &parse_error);
    if (!parse_error.empty()) {
        if (error) *error = parse_error;
        return false;
    }
    try {
        if (!root.is_object() || root["format"].as_string() != "neon.assets" ||
            root["version"].as_int(-1) != 1 || !root["assets"].is_array())
            throw std::runtime_error("unsupported or malformed asset manifest");
        std::vector<AssetRecord> loaded;
        for (size_t i = 0; i < root["assets"].size(); ++i)
            loaded.push_back(record_from_json(root["assets"][i]));
        records_ = std::move(loaded);
        return true;
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return false;
    }
}

} // namespace assets
} // namespace neon
