#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// Plain scene description passed from the GUI to the renderer.
// Kept Vulkan-free so Qt-only builds can still construct it.

#include "../utils/vector3d.h"

#include <vector>

struct RenderBody {
    Vector3D scenePosAu;
    double visualRadiusAu = 0.045;
    Vector3D color{1, 1, 1};
    bool emissive = false;
    bool hasRings = false;
    double ringTiltDegrees = 0.0;
    double ringOpacity = 0.85;
};

struct RenderTrail {
    std::vector<Vector3D> pointsAu;  // oldest first
    Vector3D color{1, 1, 1};
};
