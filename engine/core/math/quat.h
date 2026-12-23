// =============================================================================
// NEON Engine - quaternion math
// =============================================================================
#pragma once

#include "core/types.h"
#include "core/math/vec.h"
#include "core/math/mat.h"
#include <algorithm>
#include <cmath>

namespace neon {
namespace math {

struct Quat {
    f32 x = 0, y = 0, z = 0, w = 1;

    Quat() = default;
    constexpr Quat(f32 x_, f32 y_, f32 z_, f32 w_) : x(x_), y(y_), z(z_), w(w_) {}

    static Quat identity() { return Quat(0, 0, 0, 1); }

    static Quat from_axis_angle(const Vec3& axis, f32 angle) {
        Vec3 a = axis.normalized();
        f32 h = angle * 0.5f;
        f32 s = std::sin(h);
        return Quat(a.x * s, a.y * s, a.z * s, std::cos(h));
    }

    static Quat from_euler(f32 pitch, f32 yaw, f32 roll) {
        f32 cp = std::cos(pitch * 0.5f), sp = std::sin(pitch * 0.5f);
        f32 cy = std::cos(yaw   * 0.5f), sy = std::sin(yaw   * 0.5f);
        f32 cr = std::cos(roll  * 0.5f), sr = std::sin(roll  * 0.5f);
        return Quat(
            sp*cy*cr + cp*sy*sr,
            cp*sy*cr - sp*cy*sr,
            cp*cy*sr - sp*sy*cr,
            cp*cy*cr + sp*sy*sr);
    }

    Quat operator*(const Quat& o) const {
        return Quat(
            w*o.x + x*o.w + y*o.z - z*o.y,
            w*o.y - x*o.z + y*o.w + z*o.x,
            w*o.z + x*o.y - y*o.x + z*o.w,
            w*o.w - x*o.x - y*o.y - z*o.z);
    }

    Quat normalized() const {
        f32 l = std::sqrt(x*x + y*y + z*z + w*w);
        if (l < 1e-8f) return identity();
        f32 inv = 1.0f / l;
        return Quat(x*inv, y*inv, z*inv, w*inv);
    }

    Quat conjugate() const { return Quat(-x, -y, -z, w); }

    Vec3 rotate(const Vec3& v) const {
        // q * (v,0) * q^-1
        Vec3 qv(x, y, z);
        Vec3 t = cross(qv, v) * 2.0f;
        return v + t * w + cross(qv, t);
    }

    // Spherical linear interpolation.
    static Quat slerp(const Quat& a, const Quat& b, f32 t) {
        const Quat aa = a.normalized();
        Quat bb = b.normalized();
        f32 dotp = aa.x*bb.x + aa.y*bb.y + aa.z*bb.z + aa.w*bb.w;
        dotp = std::max(-1.0f, std::min(1.0f, dotp));
        if (dotp < 0.0f) {
            bb = Quat(-bb.x, -bb.y, -bb.z, -bb.w);
            dotp = -dotp;
        }
        if (dotp > 0.9995f) {
            Quat r(aa.x + (bb.x - aa.x)*t, aa.y + (bb.y - aa.y)*t,
                   aa.z + (bb.z - aa.z)*t, aa.w + (bb.w - aa.w)*t);
            return r.normalized();
        }
        f32 theta = std::acos(dotp);
        f32 so = std::sin(theta);
        f32 wa = std::sin((1.0f - t) * theta) / so;
        f32 wb = std::sin(t * theta) / so;
        return Quat(aa.x*wa + bb.x*wb, aa.y*wa + bb.y*wb,
                    aa.z*wa + bb.z*wb, aa.w*wa + bb.w*wb).normalized();
    }

    // Convert to a 4x4 rotation matrix (column-major).
    Mat4 to_matrix() const {
        Quat q = normalized();
        f32 xx = q.x*q.x, yy = q.y*q.y, zz = q.z*q.z;
        f32 xy = q.x*q.y, xz = q.x*q.z, yz = q.y*q.z;
        f32 wx = q.w*q.x, wy = q.w*q.y, wz = q.w*q.z;
        Mat4 m = Mat4::identity();
        m(0,0) = 1 - 2*(yy + zz); m(0,1) = 2*(xy - wz);     m(0,2) = 2*(xz + wy);
        m(1,0) = 2*(xy + wz);     m(1,1) = 1 - 2*(xx + zz); m(1,2) = 2*(yz - wx);
        m(2,0) = 2*(xz - wy);     m(2,1) = 2*(yz + wx);     m(2,2) = 1 - 2*(xx + yy);
        return m;
    }

    static Quat from_matrix(const Mat4& m) {
        f32 tr = m(0,0) + m(1,1) + m(2,2);
        if (tr > 0) {
            f32 s = std::sqrt(tr + 1.0f) * 2.0f;
            return Quat((m(2,1)-m(1,2))/s, (m(0,2)-m(2,0))/s, (m(1,0)-m(0,1))/s, 0.25f*s);
        }
        if (m(0,0) > m(1,1) && m(0,0) > m(2,2)) {
            f32 s = std::sqrt(1.0f + m(0,0) - m(1,1) - m(2,2)) * 2.0f;
            return Quat(0.25f*s, (m(0,1)+m(1,0))/s, (m(0,2)+m(2,0))/s, (m(2,1)-m(1,2))/s);
        }
        if (m(1,1) > m(2,2)) {
            f32 s = std::sqrt(1.0f + m(1,1) - m(0,0) - m(2,2)) * 2.0f;
            return Quat((m(0,1)+m(1,0))/s, 0.25f*s, (m(1,2)+m(2,1))/s, (m(0,2)-m(2,0))/s);
        }
        f32 s = std::sqrt(1.0f + m(2,2) - m(0,0) - m(1,1)) * 2.0f;
        return Quat((m(0,2)+m(2,0))/s, (m(1,2)+m(2,1))/s, 0.25f*s, (m(1,0)-m(0,1))/s);
    }
};

} // namespace math
} // namespace neon
