#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.

#include "../utils/matrix4x4.h"

#include <algorithm>
#include <cmath>
#include "../utils/vector3d.h"

// Orbit camera working in scene units of astronomical units.
//
// Scene frame: the simulation's ecliptic J2000 coordinates
// (x toward the vernal equinox, z toward ecliptic north) are mapped
// to a right-handed scene frame with +Y up:
//     scene = (ecliptic.x, ecliptic.z, -ecliptic.y)
// Viewed from ecliptic north (+Y in scene space) the planets orbit
// counter-clockwise, as they do in reality.
//
// The camera orbits a target point: yaw around the scene Y axis,
// pitch above/below the ecliptic plane, distance in AU. Modes:
//   Orbit   -- target fixed (default: the Sun/barycentre area),
//              user drags to rotate, wheel to zoom.
//   Follow  -- target tracks a selected body each frame; the user
//              can still rotate/zoom around it.
//   TopDown -- directly above the target looking down -Y with
//              ecliptic +x to the right; wheel zooms.
enum class CameraMode { Orbit, Follow, TopDown };

class Camera {
public:
    Camera() = default;

    void setMode(CameraMode mode) { mode_ = mode; }
    CameraMode mode() const { return mode_; }

    void setTargetAu(const Vector3D& targetSceneAu) { target_ = targetSceneAu; }
    // Effective look-at point: the tracked target plus any pan
    // offset (gamepad right stick). In Follow mode the target
    // keeps tracking the body underneath the pan.
    Vector3D targetAu() const { return target_ + panOffsetAu_; }
    Vector3D panOffsetAu() const { return panOffsetAu_; }
    // Pan in the camera plane: positive right/up move the view
    // right/up on screen, in scene AU.
    void pan(double rightAu, double upAu);
    void resetPan() { panOffsetAu_ = {0, 0, 0}; }

    void rotate(double deltaYawRad, double deltaPitchRad);
    void zoom(double factor);  // factor > 1 zooms in
    void setDistanceAu(double distance);
    double distanceAu() const { return distanceAu_; }
    void setYawPitch(double yawRad, double pitchRad);

    void setAspectRatio(double aspect) { aspect_ = aspect; }
    void setFovDegrees(double fov) { fovDeg_ = fov; }

    Vector3D positionAu() const;
    Matrix4x4 viewMatrix() const;
    Matrix4x4 projectionMatrix() const;
    Matrix4x4 viewProjectionMatrix() const {
        return projectionMatrix() * viewMatrix();
    }

    // Ecliptic metres -> scene AU.
    static Vector3D toSceneAu(const Vector3D& eclipticMetres);

private:
    CameraMode mode_ = CameraMode::Orbit;
    Vector3D target_{0, 0, 0};
    Vector3D panOffsetAu_{0, 0, 0};
    double distanceAu_ = 14.0;
    double yawRad_ = 0.6;
    double pitchRad_ = 0.55;
    double fovDeg_ = 50.0;
    double aspect_ = 1.6;
};

// Documented visual size scale (see README): Sun 0.30 AU; planets
// 0.045 AU * sqrt(R / R_earth), capped at 0.15 AU. Positions are
// true to scale; body sizes are deliberately exaggerated so
// planets are visible at system scale.
inline double visualRadiusAu(double meanRadiusKm, bool emissive) {
    if (emissive) return 0.30;
    return std::min(0.15, 0.045 * std::sqrt(meanRadiusKm / 6371.0));
}
