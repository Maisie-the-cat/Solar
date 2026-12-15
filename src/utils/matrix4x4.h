#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.

#include "vector3d.h"

#include <array>
#include <cstddef>

// 4x4 matrix, column-major storage (data[col*4 + row]), matching the
// layout GLSL/SPIR-V expects for a mat4 uniform. Multiplication is
// the usual mathematical product: (A * B) * v == A * (B * v).
class Matrix4x4 {
public:
    std::array<double, 16> data{};

    Matrix4x4() : data{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1} {}

    double& operator()(int row, int col) {
        return data[static_cast<std::size_t>(col * 4 + row)];
    }
    double operator()(int row, int col) const {
        return data[static_cast<std::size_t>(col * 4 + row)];
    }

    static Matrix4x4 identity();
    static Matrix4x4 translation(const Vector3D& v);
    static Matrix4x4 scale(double s);
    static Matrix4x4 rotationX(double radians);
    static Matrix4x4 rotationY(double radians);
    static Matrix4x4 rotationZ(double radians);

    // Right-handed perspective projection for Vulkan clip space:
    // NDC x in [-1,1], y in [-1,1] with y pointing DOWN the
    // framebuffer (hence the negated [1][1] term), depth in [0,1].
    // The view space convention is right-handed with the camera
    // looking down -Z, as produced by lookAt().
    static Matrix4x4 perspectiveVulkan(double fovDegrees, double aspect,
                                       double nearPlane, double farPlane);

    // Right-handed view matrix: camera at eye looking at center,
    // -Z forward, +Y up (before the Vulkan projection y-flip).
    static Matrix4x4 lookAt(const Vector3D& eye, const Vector3D& center,
                            const Vector3D& up);

    Matrix4x4 operator*(const Matrix4x4& other) const;
    Vector3D transformPoint(const Vector3D& v) const;

    // Column-major float copy for uploading to the GPU.
    std::array<float, 16> toFloatArray() const;
};
