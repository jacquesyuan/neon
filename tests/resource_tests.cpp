#include "catch_amalgamated.hpp"

#include "core/platform/fs.h"
#include "resources/resource_manager.h"

#include <stdexcept>
#include <string>
#include <vector>

TEST_CASE("resource manager caches, reloads, and preserves handle lifetime", "[resources]") {
    const std::string path = neon::fs::join(neon::fs::temp_dir(), "neon_resource_test.txt");
    REQUIRE(neon::fs::write_file(path, "before"));

    neon::resources::ResourceManager manager;
    int loads = 0;
    auto loader = [&](const std::string& loader_path) {
        ++loads;
        std::string contents;
        if (!neon::fs::read_file(loader_path, contents)) throw std::runtime_error("read failed");
        return std::make_shared<std::string>(std::move(contents));
    };

    auto first = manager.load<std::string>(path, loader);
    auto cached = manager.load<std::string>(path, loader);
    REQUIRE(loads == 1);
    REQUIRE(first.valid());
    REQUIRE(*first == "before");
    REQUIRE(*cached == "before");
    REQUIRE(manager.cached_count() == 1);

    REQUIRE(neon::fs::write_file(path, "after"));
    REQUIRE(manager.reload(path));
    REQUIRE(*first == "before"); // old handle keeps the old allocation alive
    auto reloaded = manager.get<std::string>(path);
    REQUIRE(reloaded.valid());
    REQUIRE(*reloaded == "after");

    auto bytes = manager.load_bytes(path);
    REQUIRE(bytes.valid());
    REQUIRE(bytes->size() == 5);
    REQUIRE(manager.cached_count() == 2);
    REQUIRE(manager.unload(path) == 2);
    REQUIRE(manager.cached_count() == 0);
    REQUIRE(*first == "before");

    REQUIRE_THROWS_AS(manager.load_text(path + ".missing"), std::runtime_error);
    REQUIRE(neon::fs::remove(path));
}
