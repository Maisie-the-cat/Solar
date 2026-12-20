// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "camera.h"

#include "../utils/constants.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kMinDistanceAu = 0.0005;
constexpr double kMaxDistanceAu = 400.0;
}  // namespace

Vector3D Camera::toSceneAu(const Vector3D& eclipticMetres) {
    const double inv = 1.0 / Constants::AU;
    return {eclipticMetres.x * inv, eclipticMetres.z * inv,
            -eclipticMetres.y * inv};
}

void Camera::rotate(double deltaYawRad, double deltaPitchRad) {
    if (mode_ == CameraMode::TopDown) return;
    yawRad_ += deltaYawRad;
    // Keep pitch off the poles so the up vector stays well defined.
    pitchRad_ = std::clamp(pitchRad_ + deltaPitchRad,
                           -kPi / 2 + 0.01, kPi / 2 - 0.01);
}

void Camera::zoom(double factor) {
    if (!(factor > 0.0) || !std::isfinite(factor)) return;
    setDistanceAu(distanceAu_ / factor);
}

void Camera::setDistanceAu(double distance) {
    if (!std::isfinite(distance)) return;
    distanceAu_ = std::clamp(distance, kMinDistanceAu, kMaxDistanceAu);
}

void Camera::setYawPitch(double yawRad, double pitchRad) {
    yawRad_ = yawRad;
    pitchRad_ = std::clamp(pitchRad, -kPi / 2 + 0.01, kPi / 2 - 0.01);
}

void Camera::pan(double rightAu, double upAu) {
    if (!std::isfinite(rightAu) || !std::isfinite(upAu)) return;
    if (mode_ == CameraMode::TopDown) {
        // Screen right is scene +X, screen up is scene -Z.
        panOffsetAu_ += Vector3D{rightAu, 0, -upAu};
        return;
    }
    // Camera basis from yaw/pitch: forward points from the camera
    // toward the target; right = forward x world-up normalised,
    // true up = right x forward. Panning the look-at point along
    // +right/+up moves the view right/up on screen.
    const double cp = std::cos(pitchRad_);
    const Vector3D forward{-cp * std::sin(yawRad_),
                           -std::sin(pitchRad_),
                           -cp * std::cos(yawRad_)};
    const Vector3D right = forward.cross(Vector3D{0, 1, 0}).normalized();
    const Vector3D up = right.cross(forward).normalized();
    panOffsetAu_ += right * rightAu + up * upAu;
}

Vector3D Camera::positionAu() const {
    if (mode_ == CameraMode::TopDown) {
        return targetAu() + Vector3D{0, distanceAu_, 0};
    }
    const double cp = std::cos(pitchRad_);
    return targetAu() + Vector3D{distanceAu_ * cp * std::sin(yawRad_),
                                 distanceAu_ * std::sin(pitchRad_),
                                 distanceAu_ * cp * std::cos(yawRad_)};
}

Matrix4x4 Camera::viewMatrix() const {
    // In top-down mode the view direction is -Y, so "up" on screen
    // is ecliptic +y, which is scene -Z; that puts ecliptic +x to
    // the right and orbits counter-clockwise on screen.
    const Vector3D up = (mode_ == CameraMode::TopDown)
                            ? Vector3D{0, 0, -1}
                            : Vector3D{0, 1, 0};
    return Matrix4x4::lookAt(positionAu(), targetAu(), up);
}

Matrix4x4 Camera::projectionMatrix() const {
    // Near plane scales with distance so close follow views are not
    // clipped and far views keep depth precision. Far plane covers
    // Neptune's orbit (30 AU) from any allowed camera distance.
    const double nearPlane = std::max(0.0005, distanceAu_ * 0.01);
    const double farPlane = distanceAu_ + 200.0;
    return Matrix4x4::perspectiveVulkan(fovDeg_, aspect_, nearPlane, farPlane);
}
