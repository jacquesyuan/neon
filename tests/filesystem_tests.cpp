#include "catch_amalgamated.hpp"

#include "core/platform/fs.h"

TEST_CASE("path normalization preserves Windows and UNC roots", "[filesystem]") {
    REQUIRE(neon::fs::normalize(R"(C:\Users\neon\..\assets)") == "C:/Users/assets");
    REQUIRE(neon::fs::normalize("C:/") == "C:/");
    REQUIRE(neon::fs::normalize("C:foo/../bar") == "C:bar");
    REQUIRE(neon::fs::normalize("//server/share/assets/../triangle.obj") ==
            "//server/share/triangle.obj");
    REQUIRE(neon::fs::normalize("/tmp/../var") == "/var");
}

TEST_CASE("path joins preserve absolute Windows paths", "[filesystem]") {
    REQUIRE(neon::fs::join("C:/project", "assets/triangle.obj") ==
            "C:/project/assets/triangle.obj");
    REQUIRE(neon::fs::join("C:/project", "D:/shared/triangle.obj") ==
            "D:/shared/triangle.obj");
    REQUIRE(neon::fs::join("C:/project", R"(\\server\share\triangle.obj)") ==
            "//server/share/triangle.obj");
    REQUIRE(neon::fs::absolute("D:/a/neon/tests/data") == "D:/a/neon/tests/data");
    REQUIRE(neon::fs::dirname("C:/triangle.obj") == "C:/");
    REQUIRE(neon::fs::dirname("C:/assets/triangle.obj") == "C:/assets");
}
