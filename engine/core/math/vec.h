// =============================================================================
// NEON Engine - vector math (Vec2 / Vec3 / Vec4)
// =============================================================================
#pragma once

#include "core/types.h"
#include "core/math/math_utils.h"
#include <cmath>

namespace neon {
namespace math {

template <typename T>
struct TVec2 {
    T x = T(0), y = T(0);
    TVec2() = default;
    constexpr TVec2(T x_, T y_) : x(x_), y(y_) {}
    constexpr explicit TVec2(T v) : x(v), y(v) {}

    T& operator[](int i) { return (&x)[i]; }
    const T& operator[](int i) const { return (&x)[i]; }

    TVec2 operator+(const TVec2& o) const { return {x + o.x, y + o.y}; }
    TVec2 operator-(const TVec2& o) const { return {x - o.x, y - o.y}; }
    TVec2 operator*(T s) const { return {x * s, y * s}; }
    TVec2 operator/(T s) const { return {x / s, y / s}; }
    TVec2 operator-() const { return {-x, -y}; }
    TVec2& operator+=(const TVec2& o) { x += o.x; y += o.y; return *this; }
    TVec2& operator-=(const TVec2& o) { x -= o.x; y -= o.y; return *this; }
    TVec2& operator*=(T s) { x *= s; y *= s; return *this; }
    bool operator==(const TVec2& o) const { return x == o.x && y == o.y; }

    T length_sq() const { return x * x + y * y; }
    T length() const { return std::sqrt(length_sq()); }
};

template <typename T>
struct TVec3 {
    T x = T(0), y = T(0), z = T(0);
    TVec3() = default;
    constexpr TVec3(T x_, T y_, T z_) : x(x_), y(y_), z(z_) {}
    constexpr explicit TVec3(T v) : x(v), y(v), z(v) {}
    TVec3(const TVec2<T>& v, T z_) : x(v.x), y(v.y), z(z_) {}

    T& operator[](int i) { return (&x)[i]; }
    const T& operator[](int i) const { return (&x)[i]; }

    TVec3 operator+(const TVec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    TVec3 operator-(const TVec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    TVec3 operator*(T s) const { return {x * s, y * s, z * s}; }
    TVec3 operator/(T s) const { return {x / s, y / s, z / s}; }
    TVec3 operator*(const TVec3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    TVec3 operator-() const { return {-x, -y, -z}; }
    TVec3& operator+=(const TVec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    TVec3& operator-=(const TVec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    TVec3& operator*=(T s) { x *= s; y *= s; z *= s; return *this; }
    bool operator==(const TVec3& o) const { return x == o.x && y == o.y && z == o.z; }

    T length_sq() const { return x * x + y * y + z * z; }
    T length() const { return std::sqrt(length_sq()); }
    TVec3 normalized() const {
        T l = length();
        return l > T(0) ? (*this) / l : TVec3(T(0));
    }
    void normalize() {
        T l = length();
        if (l > T(0)) { x /= l; y /= l; z /= l; }
    }
};

template <typename T>
struct TVec4 {
    T x = T(0), y = T(0), z = T(0), w = T(0);
    TVec4() = default;
    constexpr TVec4(T x_, T y_, T z_, T w_) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr explicit TVec4(T v) : x(v), y(v), z(v), w(v) {}
    TVec4(const TVec3<T>& v, T w_) : x(v.x), y(v.y), z(v.z), w(w_) {}

    T& operator[](int i) { return (&x)[i]; }
    const T& operator[](int i) const { return (&x)[i]; }
    TVec3<T> xyz() const { return TVec3<T>(x, y, z); }

    T length_sq() const { return x * x + y * y + z * z + w * w; }
    T length() const { return std::sqrt(length_sq()); }
    TVec4 normalized() const {
        T l = length();
        return l > T(0) ? (*this) / l : TVec4(T(0));
    }
};

using Vec2 = TVec2<f32>;
using Vec3 = TVec3<f32>;
using Vec4 = TVec4<f32>;
using DVec3 = TVec3<f64>;

template <typename T>
T dot(const TVec3<T>& a, const TVec3<T>& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
template <typename T>
T dot(const TVec2<T>& a, const TVec2<T>& b) {
    return a.x * b.x + a.y * b.y;
}
template <typename T>
T dot(const TVec4<T>& a, const TVec4<T>& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

template <typename T>
TVec3<T> cross(const TVec3<T>& a, const TVec3<T>& b) {
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

template <typename T>
T length(const TVec3<T>& v) { return v.length(); }
template <typename T>
T distance(const TVec3<T>& a, const TVec3<T>& b) { return (a - b).length(); }

template <typename T>
TVec3<T> lerp(const TVec3<T>& a, const TVec3<T>& b, T t) {
    return a + (b - a) * t;
}

template <typename T>
TVec3<T> reflect(const TVec3<T>& i, const TVec3<T>& n) {
    return i - n * (T(2) * dot(i, n));
}

// Spherical linear interpolation of unit vectors.
template <typename T>
TVec3<T> slerp(const TVec3<T>& a, const TVec3<T>& b, T t) {
    T d = math::clamp(dot(a, b), T(-1), T(1));
    T theta = std::acos(d) * t;
    TVec3<T> rel = (b - a * d).normalized();
    return a * std::cos(theta) + rel * std::sin(theta);
}

} // namespace math
} // namespace neon
