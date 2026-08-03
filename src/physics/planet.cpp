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

void Planet::update(double dt) {
    // Update velocity using current acceleration (v = v + a*dt)
    velocity += acceleration * dt;
    
    // Update position using current velocity (x = x + v*dt)
    position += velocity * dt;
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
    
    // Avoid division by zero and extreme forces at very close distances
    if (distanceSquared < 1e6) { // ~1km minimum distance
        distanceSquared = 1e6;
    }
    
    double distance = sqrt(distanceSquared);
    double accelerationMagnitude = PlanetaryData::G * other.mass / distanceSquared;
    
    // Direction from this planet to other planet
    Vector3D accelerationVector = direction.normalized() * accelerationMagnitude;
    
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
