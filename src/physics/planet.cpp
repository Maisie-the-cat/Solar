#include "planet.h"
#include "../data/planetary_data.h"
#include <cmath>

Planet::Planet(const std::string& name, const Vector3D& position,
               const Vector3D& velocity, double mass, double radius,
               const Vector3D& color, bool hasRings)
    : name(name), position(position), velocity(velocity), 
      mass(mass), radius(radius), color(color), hasRings(hasRings) {
    acceleration = Vector3D::zero();
}

void Planet::updatePosition(double dt) {
    // Update position using current velocity (x = x + v*dt)
    position += velocity * dt;
}

void Planet::updateVelocity(double dt) {
    // Update velocity using current acceleration (v = v + a*dt)
    velocity += acceleration * dt;
}

void Planet::resetAcceleration() {
    acceleration = Vector3D::zero();
}

void Planet::addAcceleration(const Vector3D& accel) {
    acceleration += accel;
}

Vector3D Planet::gravitationalAcceleration(const Planet& other) const {
    // F = G * m1 * m2 / r²
    // a = F / m1 = G * m2 / r²
    Vector3D direction = other.position - position;
    double distanceSquared = direction.magnitudeSquared();
    
    // Softening parameter to prevent numerical instability at close distances
    // This implements a Plummer potential: 1/(r² + ε²) where ε = 1km
    const double epsilon = 1e6; // 1km softening parameter
    const double epsilonSquared = epsilon * epsilon;
    
    // Use softened distance to avoid singularities
    double denominator = distanceSquared + epsilonSquared;
    double distance = sqrt(denominator);
    
    // Calculate acceleration magnitude with softened potential
    // a = G * m2 / (r² + ε²)^(3/2) * r
    double accelerationMagnitude = PlanetaryData::G * other.mass / (denominator * distance);
    
    // Direction from this planet to other planet
    Vector3D accelerationVector = direction * (accelerationMagnitude / distance);
    
    return accelerationVector;
}

double Planet::distanceTo(const Planet& other) const {
    return position.distanceTo(other.position);
}

double Planet::kineticEnergy() const {
    return 0.5 * mass * velocity.magnitudeSquared();
}

double Planet::potentialEnergy(const Planet& other) const {
    double distance = distanceTo(other);
    // Avoid division by zero
    if (distance < 1e3) distance = 1e3;
    return -PlanetaryData::G * mass * other.mass / distance;
}

double Planet::mechanicalEnergy(const Planet& other) const {
    return kineticEnergy() + potentialEnergy(other);
}
