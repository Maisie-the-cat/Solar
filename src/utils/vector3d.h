#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.

#include <cmath>
#include <ostream>

// Minimal double-precision 3-vector. Physics state is double
// precision throughout: positions are ~1e11 m and velocities
// ~1e4 m/s, which float cannot represent usefully.
struct Vector3D {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    constexpr Vector3D() = default;
    constexpr Vector3D(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

    constexpr Vector3D operator+(const Vector3D& o) const {
        return {x + o.x, y + o.y, z + o.z};
    }
    constexpr Vector3D operator-(const Vector3D& o) const {
        return {x - o.x, y - o.y, z - o.z};
    }
    constexpr Vector3D operator-() const { return {-x, -y, -z}; }
    constexpr Vector3D operator*(double s) const { return {x * s, y * s, z * s}; }
    constexpr Vector3D operator/(double s) const { return {x / s, y / s, z / s}; }

    constexpr Vector3D& operator+=(const Vector3D& o) {
        x += o.x; y += o.y; z += o.z;
        return *this;
    }
    constexpr Vector3D& operator-=(const Vector3D& o) {
        x -= o.x; y -= o.y; z -= o.z;
        return *this;
    }
    constexpr Vector3D& operator*=(double s) {
        x *= s; y *= s; z *= s;
        return *this;
    }

    constexpr double dot(const Vector3D& o) const {
        return x * o.x + y * o.y + z * o.z;
    }
    constexpr Vector3D cross(const Vector3D& o) const {
        return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x};
    }
    constexpr double magnitudeSquared() const { return dot(*this); }
    double magnitude() const { return std::sqrt(magnitudeSquared()); }
    double distanceTo(const Vector3D& o) const { return (*this - o).magnitude(); }

    // Unit vector; returns the zero vector for a zero input rather
    // than NaNs, so callers must check magnitude if direction matters.
    Vector3D normalized() const {
        const double m = magnitude();
        return m > 0.0 ? *this / m : Vector3D{};
    }

    bool isFinite() const {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }

    static constexpr Vector3D zero() { return {}; }
};

constexpr Vector3D operator*(double s, const Vector3D& v) { return v * s; }

inline std::ostream& operator<<(std::ostream& os, const Vector3D& v) {
    return os << '(' << v.x << ", " << v.y << ", " << v.z << ')';
}
