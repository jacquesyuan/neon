#include "catch_amalgamated.hpp"

#include "assets/asset_pipeline.h"
#include "core/platform/fs.h"
#include "core/platform/process.h"
#include "serialization/binary.h"

#include <string>
#include <vector>

namespace {

std::string fixture(const std::string& name) {
    return neon::fs::join(neon::fs::join(NEON_TEST_SOURCE_DIR, "tests/data"), name);
}

std::string temporary_directory() {
    return neon::fs::join(neon::fs::temp_dir(),
                          "neon_asset_tests_" + std::to_string(neon::process::pid()));
}

} // namespace

TEST_CASE("asset inspectors read real OBJ image WAV and glTF metadata", "[assets]") {
    const auto obj = neon::assets::inspect_asset(fixture("triangle.obj"));
    REQUIRE(obj.info.type == neon::assets::AssetType::Mesh);
    REQUIRE(obj.info.vertex_count == 3);
    REQUIRE(obj.info.triangle_count == 1);
    REQUIRE(obj.info.dependencies.size() == 1);
    REQUIRE(obj.payload.size() == 8 + 3 * 8 * sizeof(neon::f32) + 3 * sizeof(neon::u32));

    const auto image = neon::assets::inspect_asset(fixture("pixel.png"));
    REQUIRE(image.info.type == neon::assets::AssetType::Texture);
    REQUIRE(image.info.width == 2);
    REQUIRE(image.info.height == 1);
    REQUIRE(image.info.channels == 4);

    const auto audio = neon::assets::inspect_asset(fixture("tone.wav"));
    REQUIRE(audio.info.type == neon::assets::AssetType::Audio);
    REQUIRE(audio.info.sample_rate == 8000);
    REQUIRE(audio.info.audio_channels == 1);
    REQUIRE(audio.info.bits_per_sample == 16);
    REQUIRE(audio.info.frame_count == 8);

    const auto gltf = neon::assets::inspect_asset(fixture("triangle.gltf"));
    REQUIRE(gltf.info.mesh_count == 1);
    REQUIRE(gltf.info.scene_count == 1);
    REQUIRE(gltf.info.node_count == 1);
    REQUIRE(gltf.info.buffer_count == 1);
    REQUIRE(gltf.info.image_count == 1);
    REQUIRE(gltf.info.dependencies.size() == 2);

    const auto glb = neon::assets::inspect_asset(fixture("triangle.glb"));
    REQUIRE(glb.info.format == "glb");
    REQUIRE(glb.info.mesh_count == 1);
}

TEST_CASE("asset validation reports malformed and missing dependencies", "[assets]") {
    const auto missing = neon::assets::validate_asset(fixture("does-not-exist.obj"));
    REQUIRE_FALSE(missing.valid);
    REQUIRE_FALSE(missing.error.empty());

    const std::string directory = temporary_directory();
    REQUIRE(neon::fs::remove_all(directory));
    REQUIRE(neon::fs::make_dirs(directory));
    const std::string obj = neon::fs::join(directory, "bad.obj");
    REQUIRE(neon::fs::write_file(obj, "v 0 0 0\nf 1 2 3\n"));
    const auto invalid = neon::assets::validate_asset(obj);
    REQUIRE_FALSE(invalid.valid);
    REQUIRE(invalid.error.find("OBJ") != std::string::npos);

    const std::string dependency_obj = neon::fs::join(directory, "dependency.obj");
    REQUIRE(neon::fs::write_file(dependency_obj, "mtllib missing.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"));
    const auto missing_dependency = neon::assets::validate_asset(dependency_obj);
    REQUIRE_FALSE(missing_dependency.valid);
    REQUIRE(missing_dependency.error.find("dependency") != std::string::npos);
    REQUIRE(neon::fs::remove_all(directory));
}

TEST_CASE("asset library imports cooks caches and round trips its manifest", "[assets]") {
    const std::string directory = temporary_directory();
    REQUIRE(neon::fs::remove_all(directory));
    REQUIRE(neon::fs::make_dirs(directory));
    const std::string source = fixture("triangle.obj");

    neon::assets::AssetLibrary library(directory);
    const auto imported = library.import_file(source, "imported");
    REQUIRE(library.records().size() == 1);
    REQUIRE(neon::fs::is_file(imported.cooked_path));
    REQUIRE(imported.info.dependencies.size() == 1);
    REQUIRE(neon::fs::is_file(imported.info.dependencies[0]));

    const auto cooked = library.cook_file(source, "cooked");
    REQUIRE(neon::fs::is_file(cooked.cooked_path));
    REQUIRE(cooked.info.triangle_count == 1);
    const auto cached = library.cook_file(source, "cooked");
    REQUIRE(cached.cooked_path == cooked.cooked_path);
    REQUIRE(library.records().size() == 1);

    const std::string manifest = neon::fs::join(directory, "assets.manifest.json");
    REQUIRE(library.save_manifest(manifest));
    neon::assets::AssetLibrary loaded(directory);
    std::string error;
    REQUIRE(loaded.load_manifest(manifest, &error));
    REQUIRE(error.empty());
    REQUIRE(loaded.records().size() == 1);
    REQUIRE(loaded.records()[0].info.vertex_count == 3);

    const auto info = neon::assets::asset_info_from_json(
        neon::assets::asset_info_to_json(cooked.info), &error);
    REQUIRE(error.empty());
    REQUIRE(info.triangle_count == cooked.info.triangle_count);
    REQUIRE(info.size_bytes == cooked.info.size_bytes);
    REQUIRE(neon::fs::remove_all(directory));
}

TEST_CASE("cooked asset container has a readable versioned header", "[assets]") {
    const std::string directory = temporary_directory();
    REQUIRE(neon::fs::remove_all(directory));
    REQUIRE(neon::fs::make_dirs(directory));
    const std::string output = neon::fs::join(directory, "triangle.neonasset");
    const auto info = neon::assets::write_cooked_asset(fixture("triangle.obj"), output);
    REQUIRE(info.triangle_count == 1);

    std::vector<neon::u8> bytes;
    REQUIRE(neon::fs::read_file(output, bytes));
    neon::binary::ByteReader reader(bytes);
    REQUIRE(reader.read_u8() == 'N');
    REQUIRE(reader.read_u8() == 'E');
    REQUIRE(reader.read_u8() == 'O');
    REQUIRE(reader.read_u8() == 'N');
    REQUIRE(reader.read_u32() == 1);
    REQUIRE(reader.read_u32() == static_cast<neon::u32>(neon::assets::AssetType::Mesh));
    const auto metadata = reader.read_string();
    REQUIRE_FALSE(metadata.empty());
    const auto payload_size = reader.read_u64();
    REQUIRE(payload_size == bytes.size() - reader.offset());
    REQUIRE(reader.ok());
    REQUIRE(neon::fs::remove_all(directory));
}
