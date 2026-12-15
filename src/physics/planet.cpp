// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "planet.h"

#include "../utils/constants.h"

#include <cmath>
#include <utility>

Planet::Planet(std::string name_, Vector3D position_, Vector3D velocity_,
               double mass_, double radiusKm_, Vector3D color_,
               bool hasRings_, bool emissive_)
    : name(std::move(name_)),
      position(position_),
      velocity(velocity_),
      mass(mass_),
      radiusKm(radiusKm_),
      color(color_),
      hasRings(hasRings_),
      emissive(emissive_) {}

Vector3D Planet::gravitationalAcceleration(const Planet& other) const {
    const Vector3D r = other.position - position;
    const double eps = Constants::SOFTENING_EPSILON;
    const double r2soft = r.magnitudeSquared() + eps * eps;
    // (r^2 + eps^2)^(-3/2); r itself carries the direction and one
    // power of distance, giving the inverse-square law.
    const double inv = 1.0 / (r2soft * std::sqrt(r2soft));
    return r * (Constants::G * other.mass * inv);
}

double Planet::distanceTo(const Planet& other) const {
    return position.distanceTo(other.position);
}

double Planet::kineticEnergy() const {
    return 0.5 * mass * velocity.magnitudeSquared();
}

double Planet::potentialEnergy(const Planet& other) const {
    const double eps = Constants::SOFTENING_EPSILON;
    const double r = std::sqrt((other.position - position).magnitudeSquared() +
                               eps * eps);
    return -Constants::G * mass * other.mass / r;
}
