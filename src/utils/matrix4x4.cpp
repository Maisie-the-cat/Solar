#include "matrix4x4.h"

#include <cmath>
#include <stdexcept>

namespace {
constexpr double kPi = 3.14159265358979323846;
}

Matrix4x4 Matrix4x4::identity() {
    Matrix4x4 m;
    m.data = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    return m;
}

Matrix4x4 Matrix4x4::translation(const Vector3D& v) {
    Matrix4x4 m = identity();
    m(0, 3) = v.x;
    m(1, 3) = v.y;
    m(2, 3) = v.z;
    return m;
}

Matrix4x4 Matrix4x4::scale(double s) {
    Matrix4x4 m;
    m.data = {s,0,0,0, 0,s,0,0, 0,0,s,0, 0,0,0,1};
    return m;
}

Matrix4x4 Matrix4x4::rotationX(double a) {
    const double c = std::cos(a), s = std::sin(a);
    Matrix4x4 m = identity();
    m(1, 1) = c;  m(1, 2) = -s;
    m(2, 1) = s;  m(2, 2) = c;
    return m;
}

Matrix4x4 Matrix4x4::rotationY(double a) {
    const double c = std::cos(a), s = std::sin(a);
    Matrix4x4 m = identity();
    m(0, 0) = c;  m(0, 2) = s;
    m(2, 0) = -s; m(2, 2) = c;
    return m;
}

Matrix4x4 Matrix4x4::rotationZ(double a) {
    const double c = std::cos(a), s = std::sin(a);
    Matrix4x4 m = identity();
    m(0, 0) = c;  m(0, 1) = -s;
    m(1, 0) = s;  m(1, 1) = c;
    return m;
}

Matrix4x4 Matrix4x4::perspectiveVulkan(double fovDegrees, double aspect,
                                       double nearPlane, double farPlane) {
    if (!(aspect > 0.0) || !(nearPlane > 0.0) || !(farPlane > nearPlane) ||
        !(fovDegrees > 0.0 && fovDegrees < 180.0)) {
        throw std::invalid_argument("perspectiveVulkan: bad frustum");
    }
    const double f = 1.0 / std::tan(fovDegrees * kPi / 360.0);
    Matrix4x4 m;
    m.data.fill(0.0);
    m(0, 0) = f / aspect;
    m(1, 1) = -f;  // Vulkan NDC y points down.
    m(2, 2) = farPlane / (nearPlane - farPlane);
    m(2, 3) = (farPlane * nearPlane) / (nearPlane - farPlane);
    m(3, 2) = -1.0;
    return m;
}

Matrix4x4 Matrix4x4::lookAt(const Vector3D& eye, const Vector3D& center,
                            const Vector3D& up) {
    const Vector3D forward = (center - eye).normalized();
    if (forward.magnitudeSquared() == 0.0) {
        throw std::invalid_argument("lookAt: eye equals center");
    }
    Vector3D right = forward.cross(up);
    if (right.magnitudeSquared() < 1e-24) {
        // Up parallel to view direction: pick any orthogonal axis.
        const Vector3D fallback =
            std::abs(forward.y) < 0.9 ? Vector3D{0, 1, 0} : Vector3D{1, 0, 0};
        right = forward.cross(fallback);
    }
    right = right.normalized();
    const Vector3D trueUp = right.cross(forward);

    Matrix4x4 m = identity();
    m(0, 0) = right.x;   m(0, 1) = right.y;   m(0, 2) = right.z;
    m(0, 3) = -right.dot(eye);
    m(1, 0) = trueUp.x;  m(1, 1) = trueUp.y;  m(1, 2) = trueUp.z;
    m(1, 3) = -trueUp.dot(eye);
    m(2, 0) = -forward.x; m(2, 1) = -forward.y; m(2, 2) = -forward.z;
    m(2, 3) = forward.dot(eye);
    return m;
}

Matrix4x4 Matrix4x4::operator*(const Matrix4x4& o) const {
    Matrix4x4 r;
    r.data.fill(0.0);
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) sum += (*this)(row, k) * o(k, col);
            r(row, col) = sum;
        }
    }
    return r;
}

Vector3D Matrix4x4::transformPoint(const Vector3D& v) const {
    const double x = (*this)(0,0)*v.x + (*this)(0,1)*v.y + (*this)(0,2)*v.z + (*this)(0,3);
    const double y = (*this)(1,0)*v.x + (*this)(1,1)*v.y + (*this)(1,2)*v.z + (*this)(1,3);
    const double z = (*this)(2,0)*v.x + (*this)(2,1)*v.y + (*this)(2,2)*v.z + (*this)(2,3);
    const double w = (*this)(3,0)*v.x + (*this)(3,1)*v.y + (*this)(3,2)*v.z + (*this)(3,3);
    if (w == 0.0) throw std::invalid_argument("transformPoint: w is zero");
    return {x / w, y / w, z / w};
}

std::array<float, 16> Matrix4x4::toFloatArray() const {
    std::array<float, 16> out{};
    for (std::size_t i = 0; i < 16; ++i) out[i] = static_cast<float>(data[i]);
    return out;
}
