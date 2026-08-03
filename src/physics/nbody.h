#pragma once

#include "planet.h"
#include <vector>
#include <memory>

class NBodySimulator {
public:
    // Maximum number of bodies for DoS prevention
    static constexpr size_t MAX_BODIES = 1000;
    
    // Maximum time step to prevent simulation instability
    static constexpr double MAX_TIME_STEP = 86400.0; // 1 day
    static constexpr double MIN_TIME_STEP = 1.0;    // 1 second
    
    // Constructor
    NBodySimulator();
    
    // Initialize the solar system with NASA data
    void initializeSolarSystem();
    
    // Add a planet to the simulation
    void addPlanet(std::unique_ptr<Planet> planet);
    
    // Update the simulation by one time step
    void update(double dt);
    
    // Get all planets
    const std::vector<std::unique_ptr<Planet>>& getPlanets() const;
    
    // Get planet by name
    Planet* getPlanet(const std::string& name);
    
    // Get the Sun (central body)
    Planet* getSun();
    
    // Set time scale (1.0 = real time, >1.0 = faster, <1.0 = slower)
    void setTimeScale(double scale);
    
    // Get time scale
    double getTimeScale() const;
    
    // Calculate total energy of the system
    double calculateTotalEnergy() const;
    
    // Calculate total momentum of the system
    Vector3D calculateTotalMomentum() const;
    
    // Reset simulation to initial conditions
    void reset();
    
    // Save current state for reset
    void saveInitialState();
    
private:
    std::vector<std::unique_ptr<Planet>> planets;
    std::vector<std::unique_ptr<Planet>> initialState;
    double timeScale;
    
    // Calculate gravitational forces between all planets
    void calculateGravitationalForces();
    
    // Initialize individual planets with NASA data
    void initSun();
    void initPlanet(const std::string& name);
};
