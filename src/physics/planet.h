#pragma once

#include "../utils/vector3d.h"
#include "../data/planetary_data.h"
#include <string>

class Planet {
public:
    std::string name;
    Vector3D position;      // meters
    Vector3D velocity;      // meters/second
    Vector3D acceleration;  // meters/second²
    double mass;            // kg
    double radius;          // km
    Vector3D color;         // RGB (0-1)
    bool hasRings;
    
    // Constructor
    Planet(const std::string& name, const Vector3D& position, 
           const Vector3D& velocity, double mass, double radius,
           const Vector3D& color, bool hasRings = false);
    
    // Update position using current velocity (for Leapfrog integration)
    void updatePosition(double dt);
    
    // Update velocity using current acceleration (for Leapfrog integration)
    void updateVelocity(double dt);
    
    // Reset acceleration
    void resetAcceleration();
    
    // Add acceleration contribution
    void addAcceleration(const Vector3D& accel);
    
    // Get gravitational acceleration from another planet
    Vector3D gravitationalAcceleration(const Planet& other) const;
    
    // Get distance to another planet
    double distanceTo(const Planet& other) const;
    
    // Get kinetic energy
    double kineticEnergy() const;
    
    // Get potential energy relative to another planet
    double potentialEnergy(const Planet& other) const;
    
    // Get total mechanical energy relative to another planet
    double mechanicalEnergy(const Planet& other) const;
};
