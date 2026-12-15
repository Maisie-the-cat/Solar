#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.

#include "../utils/vector3d.h"

#include <string>

// One gravitating body. State is barycentric ecliptic J2000
// coordinates in SI units. `acceleration` is a cache maintained by
// NBodySimulator (the acceleration at the current position); it is
// not independent state.
struct Planet {
    std::string name;
    Vector3D position;      // metres
    Vector3D velocity;      // metres per second
    Vector3D acceleration;  // metres per second^2, cached
    double mass = 0.0;      // kilograms
    double radiusKm = 0.0;  // mean radius, kilometres (display/info)
    Vector3D color{1, 1, 1};  // linear RGB 0..1, display only
    bool hasRings = false;    // display only; rings are not simulated
    bool emissive = false;    // display only (the Sun)
    std::string parentName;   // empty for Sun/planets; planet for moons
    bool isMoon = false;
    double orbitalPeriodDays = 0.0;  // initial-elements period, info/trails
    double semiMajorAxisKm = 0.0;    // parent-relative for moons

    Planet() = default;
    Planet(std::string name_, Vector3D position_, Vector3D velocity_,
           double mass_, double radiusKm_, Vector3D color_,
           bool hasRings_ = false, bool emissive_ = false);

    // Acceleration of this body due to `other` alone:
    //   a = G * m_other * r_vec / (|r|^2 + eps^2)^(3/2)
    // where r_vec = other.position - position and eps is the Plummer
    // softening length (Constants::SOFTENING_EPSILON).
    Vector3D gravitationalAcceleration(const Planet& other) const;

    double distanceTo(const Planet& other) const;
    double kineticEnergy() const;
    // Softened pair potential energy, consistent with the force:
    //   U = -G * m1 * m2 / sqrt(|r|^2 + eps^2)
    double potentialEnergy(const Planet& other) const;
};
