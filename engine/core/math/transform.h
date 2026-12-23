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
        if (has_matrix_override_) return matrix_override_;
        Mat4 r = rotation.to_matrix();
        r(0,0)*=scale.x; r(1,0)*=scale.x; r(2,0)*=scale.x;
        r(0,1)*=scale.y; r(1,1)*=scale.y; r(2,1)*=scale.y;
        r(0,2)*=scale.z; r(1,2)*=scale.z; r(2,2)*=scale.z;
        r(0,3) = position.x; r(1,3) = position.y; r(2,3) = position.z;
        return r;
    }

    Vec3 forward() const {
        return has_matrix_override_ ? matrix_override_.transform_dir(Vec3(0, 0, 1)).normalized()
                                    : rotation.rotate(Vec3(0, 0, 1));
    }
    Vec3 right() const {
        return has_matrix_override_ ? matrix_override_.transform_dir(Vec3(1, 0, 0)).normalized()
                                    : rotation.rotate(Vec3(1, 0, 0));
    }
    Vec3 up() const {
        return has_matrix_override_ ? matrix_override_.transform_dir(Vec3(0, 1, 0)).normalized()
                                    : rotation.rotate(Vec3(0, 1, 0));
    }

    Transform operator*(const Transform& o) const {
        if (has_matrix_override_ || o.has_matrix_override_) {
            Transform r;
            r.matrix_override_ = to_matrix() * o.to_matrix();
            r.has_matrix_override_ = true;
            return r;
        }
        Transform r;
        r.rotation = rotation * o.rotation;
        r.scale = scale * o.scale;
        r.position = position + rotation.rotate(o.position * scale);
        return r;
    }

    // The inverse is matrix-backed because an arbitrary rotation plus
    // non-uniform scale does not always have an equivalent TRS decomposition.
    // Use to_matrix()/transform_point() on the returned transform.
    Transform inverse() const {
        Transform r;
        r.matrix_override_ = to_matrix().inverted();
        r.has_matrix_override_ = true;
        return r;
    }

    Vec3 transform_point(const Vec3& p) const {
        if (has_matrix_override_) return matrix_override_.transform_point(p);
        return position + rotation.rotate(p * scale);
    }
    Vec3 transform_dir(const Vec3& d) const {
        if (has_matrix_override_) return matrix_override_.transform_dir(d);
        return rotation.rotate(d * scale);
    }

private:
    Mat4 matrix_override_{};
    bool has_matrix_override_ = false;
};

} // namespace math
} // namespace neon
