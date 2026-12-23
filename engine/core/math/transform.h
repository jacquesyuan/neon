// =============================================================================
// NEON Engine - transform (position / rotation / scale) with matrix conversion
// =============================================================================
#pragma once

#include "core/types.h"
#include "core/math/vec.h"
#include "core/math/quat.h"
#include "core/math/mat.h"

namespace neon {
namespace math {

struct Transform {
    Vec3 position = Vec3(0,0,0);
    Quat rotation = Quat::identity();
    Vec3 scale    = Vec3(1,1,1);

    Transform() = default;
    Transform(const Vec3& p, const Quat& r = Quat::identity(), const Vec3& s = Vec3(1,1,1))
        : position(p), rotation(r), scale(s) {}

    Mat4 to_matrix() const {
        Mat4 r = rotation.to_matrix();
        r(0,0)*=scale.x; r(1,0)*=scale.x; r(2,0)*=scale.x;
        r(0,1)*=scale.y; r(1,1)*=scale.y; r(2,1)*=scale.y;
        r(0,2)*=scale.z; r(1,2)*=scale.z; r(2,2)*=scale.z;
        r(0,3) = position.x; r(1,3) = position.y; r(2,3) = position.z;
        return r;
    }

    Vec3 forward() const { return rotation.rotate(Vec3(0,0,1)); }
    Vec3 right()   const { return rotation.rotate(Vec3(1,0,0)); }
    Vec3 up()      const { return rotation.rotate(Vec3(0,1,0)); }

    Transform operator*(const Transform& o) const {
        Transform r;
        r.rotation = rotation * o.rotation;
        r.scale = scale * o.scale;
        r.position = position + rotation.rotate(o.position * scale);
        return r;
    }

    Transform inverse() const {
        Quat inv = rotation.conjugate();
        Vec3 invScale(1.0f/scale.x, 1.0f/scale.y, 1.0f/scale.z);
        Transform r;
        r.rotation = inv;
        r.scale = invScale;
        r.position = inv.rotate(position * -invScale);
        return r;
    }

    Vec3 transform_point(const Vec3& p) const {
        return position + rotation.rotate(p * scale);
    }
    Vec3 transform_dir(const Vec3& d) const {
        return rotation.rotate(d * scale);
    }
};

} // namespace math
} // namespace neon
