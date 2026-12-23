#include "catch_amalgamated.hpp"

#include "core/math/mat.h"
#include "core/math/quat.h"
#include "core/math/transform.h"

TEST_CASE("math perspective and transform inversion are consistent", "[math]") {
    const auto projection = neon::math::Mat4::perspective(neon::PI * 0.5f, 1.0f, 1.0f, 100.0f);
    REQUIRE(projection(3, 3) == 0.0f);
    REQUIRE(projection(0, 3) == 0.0f);
    REQUIRE(projection(3, 2) == -1.0f);

    neon::math::Transform transform;
    transform.position = neon::math::Vec3(1.0f, 2.0f, 3.0f);
    transform.rotation = neon::math::Quat::from_axis_angle(
        neon::math::Vec3(0.0f, 0.0f, 1.0f), neon::PI * 0.5f);
    transform.scale = neon::math::Vec3(2.0f, 3.0f, 4.0f);
    const neon::math::Vec3 point(0.25f, -0.5f, 0.75f);
    const auto round_trip = transform.inverse().transform_point(transform.transform_point(point));
    REQUIRE(round_trip.x == Catch::Approx(point.x).margin(1e-4));
    REQUIRE(round_trip.y == Catch::Approx(point.y).margin(1e-4));
    REQUIRE(round_trip.z == Catch::Approx(point.z).margin(1e-4));
}

TEST_CASE("quaternion rotation and interpolation stay normalized", "[math]") {
    const auto rotation = neon::math::Quat::from_axis_angle(
        neon::math::Vec3(0.0f, 0.0f, 1.0f), neon::PI * 0.5f);
    const auto rotated = rotation.rotate(neon::math::Vec3(1.0f, 0.0f, 0.0f));
    REQUIRE(rotated.x == Catch::Approx(0.0f).margin(1e-4));
    REQUIRE(rotated.y == Catch::Approx(1.0f).margin(1e-4));

    const auto interpolated = neon::math::Quat::slerp(
        neon::math::Quat::identity(), rotation, 0.5f);
    const float length = std::sqrt(interpolated.x * interpolated.x +
                                   interpolated.y * interpolated.y +
                                   interpolated.z * interpolated.z +
                                   interpolated.w * interpolated.w);
    REQUIRE(length == Catch::Approx(1.0f).margin(1e-4));
}

TEST_CASE("scalar interpolation handles degenerate edges", "[math]") {
    REQUIRE(neon::math::smoothstep(1.0f, 1.0f, 0.0f) == 0.0f);
    REQUIRE(neon::math::smoothstep(1.0f, 1.0f, 1.0f) == 1.0f);
    REQUIRE(neon::math::move_toward(0.0f, 1.0f, -0.25f) == 0.25f);
}
