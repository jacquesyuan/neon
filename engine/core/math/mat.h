// =============================================================================
// NEON Engine - matrix math (Mat3 / Mat4), column-major (OpenGL/GLSL convention)
// =============================================================================
#pragma once

#include "core/types.h"
#include "core/math/vec.h"
#include <cmath>

namespace neon {
namespace math {

struct Mat3 {
    f32 m[9] = {1,0,0, 0,1,0, 0,0,1}; // column-major: m[col*3+row]

    Mat3() = default;
    explicit Mat3(const f32* v) { for (int i = 0; i < 9; i++) m[i] = v[i]; }

    f32& operator()(int row, int col) { return m[col * 3 + row]; }
    f32  operator()(int row, int col) const { return m[col * 3 + row]; }

    static Mat3 identity() { return Mat3(); }
    Mat3 transposed() const {
        Mat3 r;
        for (int c = 0; c < 3; c++)
            for (int r2 = 0; r2 < 3; r2++)
                r(c, r2) = (*this)(r2, c);
        return r;
    }
};

struct Mat4 {
    // Column-major storage: m[col*4 + row]
    f32 m[16] = {
        1,0,0,0,
        0,1,0,0,
        0,0,1,0,
        0,0,0,1
    };

    Mat4() = default;
    explicit Mat4(const f32* v) { for (int i = 0; i < 16; i++) m[i] = v[i]; }

    f32& operator()(int row, int col) { return m[col * 4 + row]; }
    f32  operator()(int row, int col) const { return m[col * 4 + row]; }

    static Mat4 identity() { return Mat4(); }

    Mat4 operator*(const Mat4& o) const {
        Mat4 r;
        for (int c = 0; c < 4; c++) {
            for (int row = 0; row < 4; row++) {
                f32 s = 0;
                for (int k = 0; k < 4; k++) s += (*this)(row, k) * o(k, c);
                r(row, c) = s;
            }
        }
        return r;
    }

    Vec4 operator*(const Vec4& v) const {
        return Vec4(
            m[0]*v.x + m[4]*v.y + m[8]*v.z  + m[12]*v.w,
            m[1]*v.x + m[5]*v.y + m[9]*v.z  + m[13]*v.w,
            m[2]*v.x + m[6]*v.y + m[10]*v.z + m[14]*v.w,
            m[3]*v.x + m[7]*v.y + m[11]*v.z + m[15]*v.w);
    }

    Vec3 transform_point(const Vec3& p) const {
        Vec4 r = (*this) * Vec4(p, 1.0f);
        return Vec3(r.x, r.y, r.z) / r.w;
    }
    Vec3 transform_dir(const Vec3& d) const {
        Vec4 r = (*this) * Vec4(d, 0.0f);
        return Vec3(r.x, r.y, r.z);
    }

    Mat4 transposed() const {
        Mat4 r;
        for (int c = 0; c < 4; c++)
            for (int row = 0; row < 4; row++)
                r(row, c) = (*this)(row, c);
        return r;
    }

    // Full 4x4 inverse via cofactor expansion.
    Mat4 inverted() const {
        Mat4 inv;
        const f32* a = m;
        f32 invm[16];
        invm[0]  =  a[5]*a[10]*a[15] - a[5]*a[11]*a[14] - a[9]*a[6]*a[15]
                  + a[9]*a[7]*a[14] + a[13]*a[6]*a[11] - a[13]*a[7]*a[10];
        invm[4]  = -a[4]*a[10]*a[15] + a[4]*a[11]*a[14] + a[8]*a[6]*a[15]
                  - a[8]*a[7]*a[14] - a[12]*a[6]*a[11] + a[12]*a[7]*a[10];
        invm[8]  =  a[4]*a[9]*a[15] - a[4]*a[11]*a[13] - a[8]*a[5]*a[15]
                  + a[8]*a[7]*a[13] + a[12]*a[5]*a[11] - a[12]*a[7]*a[9];
        invm[12] = -a[4]*a[9]*a[14] + a[4]*a[10]*a[13] + a[8]*a[5]*a[14]
                  - a[8]*a[6]*a[13] - a[12]*a[5]*a[10] + a[12]*a[6]*a[9];
        invm[1]  = -a[1]*a[10]*a[15] + a[1]*a[11]*a[14] + a[9]*a[2]*a[15]
                  - a[9]*a[3]*a[14] - a[13]*a[2]*a[11] + a[13]*a[3]*a[10];
        invm[5]  =  a[0]*a[10]*a[15] - a[0]*a[11]*a[14] - a[8]*a[2]*a[15]
                  + a[8]*a[3]*a[14] + a[12]*a[2]*a[11] - a[12]*a[3]*a[10];
        invm[9]  = -a[0]*a[9]*a[15] + a[0]*a[11]*a[13] + a[8]*a[1]*a[15]
                  - a[8]*a[3]*a[13] - a[12]*a[1]*a[11] + a[12]*a[3]*a[9];
        invm[13] =  a[0]*a[9]*a[14] - a[0]*a[10]*a[13] - a[8]*a[1]*a[14]
                  + a[8]*a[2]*a[13] + a[12]*a[1]*a[10] - a[12]*a[2]*a[9];
        invm[2]  =  a[1]*a[6]*a[15] - a[1]*a[7]*a[14] - a[5]*a[2]*a[15]
                  + a[5]*a[3]*a[14] + a[13]*a[2]*a[7] - a[13]*a[3]*a[6];
        invm[6]  = -a[0]*a[6]*a[15] + a[0]*a[7]*a[14] + a[4]*a[2]*a[15]
                  - a[4]*a[3]*a[14] - a[12]*a[2]*a[7] + a[12]*a[3]*a[6];
        invm[10] =  a[0]*a[5]*a[15] - a[0]*a[7]*a[13] - a[4]*a[1]*a[15]
                  + a[4]*a[3]*a[13] + a[12]*a[1]*a[7] - a[12]*a[3]*a[5];
        invm[14] = -a[0]*a[5]*a[14] + a[0]*a[6]*a[13] + a[4]*a[1]*a[14]
                  - a[4]*a[2]*a[13] - a[12]*a[1]*a[6] + a[12]*a[2]*a[5];
        invm[3]  = -a[1]*a[6]*a[11] + a[1]*a[7]*a[10] + a[5]*a[2]*a[11]
                  - a[5]*a[3]*a[10] - a[9]*a[2]*a[7] + a[9]*a[3]*a[6];
        invm[7]  =  a[0]*a[6]*a[11] - a[0]*a[7]*a[10] - a[4]*a[2]*a[11]
                  + a[4]*a[3]*a[10] + a[8]*a[2]*a[7] - a[8]*a[3]*a[6];
        invm[11] = -a[0]*a[5]*a[11] + a[0]*a[7]*a[9] + a[4]*a[1]*a[11]
                  - a[4]*a[3]*a[9] - a[8]*a[1]*a[7] + a[8]*a[3]*a[5];
        invm[15] =  a[0]*a[5]*a[10] - a[0]*a[6]*a[9] - a[4]*a[1]*a[10]
                  + a[4]*a[2]*a[9] + a[8]*a[1]*a[6] - a[8]*a[2]*a[5];

        f32 det = a[0]*invm[0] + a[1]*invm[4] + a[2]*invm[8] + a[3]*invm[12];
        if (std::abs(det) < 1e-12f) return Mat4(); // singular -> identity fallback
        f32 id = 1.0f / det;
        for (int i = 0; i < 16; i++) inv.m[i] = invm[i] * id;
        return inv;
    }

    static Mat4 translation(const Vec3& t) {
        Mat4 r = identity();
        r(0,3) = t.x; r(1,3) = t.y; r(2,3) = t.z;
        return r;
    }
    static Mat4 scaling(const Vec3& s) {
        Mat4 r = identity();
        r(0,0) = s.x; r(1,1) = s.y; r(2,2) = s.z;
        return r;
    }
    static Mat4 rotation_axis(const Vec3& axis_in, f32 angle) {
        Vec3 a = axis_in.normalized();
        f32 c = std::cos(angle), s = std::sin(angle), t = 1 - c;
        Mat4 r;
        r(0,0) = t*a.x*a.x + c;       r(0,1) = t*a.x*a.y - s*a.z;  r(0,2) = t*a.x*a.z + s*a.y;
        r(1,0) = t*a.x*a.y + s*a.z;   r(1,1) = t*a.y*a.y + c;      r(1,2) = t*a.y*a.z - s*a.x;
        r(2,0) = t*a.x*a.z - s*a.y;   r(2,1) = t*a.y*a.z + s*a.x;  r(2,2) = t*a.z*a.z + c;
        r(3,3) = 1.0f;
        return r;
    }
    static Mat4 rotation_euler(f32 pitch, f32 yaw, f32 roll) {
        // R = Rx(pitch) * Ry(yaw) * Rz(roll)
        Mat4 rx = rotation_axis(Vec3(1,0,0), pitch);
        Mat4 ry = rotation_axis(Vec3(0,1,0), yaw);
        Mat4 rz = rotation_axis(Vec3(0,0,1), roll);
        return rx * ry * rz;
    }
    static Mat4 perspective(f32 fovy, f32 aspect, f32 nearP, f32 farP) {
        Mat4 r;
        for (f32& value : r.m) value = 0.0f;
        f32 f = 1.0f / std::tan(fovy * 0.5f);
        r(0,0) = f / aspect;
        r(1,1) = f;
        r(2,2) = (farP + nearP) / (nearP - farP);
        r(2,3) = (2.0f * farP * nearP) / (nearP - farP);
        r(3,2) = -1.0f;
        return r;
    }
    static Mat4 ortho(f32 l, f32 r, f32 b, f32 t, f32 n, f32 f) {
        Mat4 o = identity();
        o(0,0) = 2.0f / (r - l); o(0,3) = -(r + l) / (r - l);
        o(1,1) = 2.0f / (t - b); o(1,3) = -(t + b) / (t - b);
        o(2,2) = -2.0f / (f - n); o(2,3) = -(f + n) / (f - n);
        return o;
    }
    static Mat4 look_at(const Vec3& eye, const Vec3& target, const Vec3& up) {
        Vec3 f = (target - eye).normalized();
        Vec3 s = cross(f, up).normalized();
        Vec3 u = cross(s, f);
        Mat4 r = identity();
        r(0,0) = s.x; r(0,1) = s.y; r(0,2) = s.z;
        r(1,0) = u.x; r(1,1) = u.y; r(1,2) = u.z;
        r(2,0) = -f.x; r(2,1) = -f.y; r(2,2) = -f.z;
        r(0,3) = -dot(s, eye);
        r(1,3) = -dot(u, eye);
        r(2,3) =  dot(f, eye);
        return r;
    }
};

} // namespace math
} // namespace neon
