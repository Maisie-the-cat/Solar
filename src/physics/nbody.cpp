#include "nbody.h"
#include "../data/planetary_data.h"
#include <iostream>
#include <algorithm> // for std::clamp, std::min

NBodySimulator::NBodySimulator() : timeScale(1.0) {
    PlanetaryData::initialize();
}

void NBodySimulator::initializeSolarSystem() {
    planets.clear();
    
    // Initialize Sun first (central body)
    initSun();
    
    // Initialize all planets
    const auto& planetNames = PlanetaryData::getPlanetNames();
    for (const auto& name : planetNames) {
        initPlanet(name);
    }
    
    // Save initial state
    saveInitialState();
    
    std::cout << "Solar system initialized with " << planets.size() << " bodies" << std::endl;
}

void NBodySimulator::initSun() {
    const auto& sunData = PlanetaryData::getPlanetData("Sun");
    
    // Sun starts at origin with zero velocity
    auto sun = std::make_unique<Planet>(
        "Sun",
        Vector3D(0, 0, 0),
        Vector3D(0, 0, 0),
        sunData.physical.mass,
        sunData.physical.radius,
        sunData.physical.color,
        sunData.hasRings
    );
    
    planets.push_back(std::move(sun));
}

void NBodySimulator::initPlanet(const std::string& name) {
    const auto& planetData = PlanetaryData::getPlanetData(name);
    
    // Calculate initial position and velocity from orbital elements
    double x, y, z, vx, vy, vz;
    PlanetaryData::calculateInitialState(
        planetData.orbital,
        x, y, z, vx, vy, vz
    );
    
    auto planet = std::make_unique<Planet>(
        name,
        Vector3D(x, y, z),
        Vector3D(vx, vy, vz),
        planetData.physical.mass,
        planetData.physical.radius,
        planetData.physical.color,
        planetData.hasRings
    );
    
    planets.push_back(std::move(planet));
    
    std::cout << "Initialized " << name 
              << " at (" << x/PlanetaryData::AU << ", " 
              << y/PlanetaryData::AU << ", " 
              << z/PlanetaryData::AU << ") AU" << std::endl;
}

void NBodySimulator::addPlanet(std::unique_ptr<Planet> planet) {
    planets.push_back(std::move(planet));
}

void NBodySimulator::update(double dt) {
    // Security: Enforce time step limits to prevent DoS
    dt = std::clamp(dt, MIN_TIME_STEP, MAX_TIME_STEP);
    
    // Scale the time step
    dt *= timeScale;
    
    // Security: Enforce maximum time step after scaling
    dt = std::min(dt, MAX_TIME_STEP);
    
    // Leapfrog Integration (symplectic, better for orbital mechanics)
    // Step 1: Update velocities by half step using current accelerations
    for (auto& planet : planets) {
        planet->updateVelocity(dt / 2.0);
    }
    
    // Step 2: Update positions by full step using new velocities
    calculateGravitationalForces();
    for (auto& planet : planets) {
        planet->updatePosition(dt);
    }
    
    // Step 3: Update velocities by half step using new accelerations
    calculateGravitationalForces();
    for (auto& planet : planets) {
        planet->updateVelocity(dt / 2.0);
    }
}

void NBodySimulator::calculateGravitationalForces() {
    // Reset all accelerations
    for (auto& planet : planets) {
        planet->resetAcceleration();
    }
    
    // Calculate gravitational acceleration for each pair of planets
    for (size_t i = 0; i < planets.size(); ++i) {
        for (size_t j = i + 1; j < planets.size(); ++j) {
            Planet& p1 = *planets[i];
            Planet& p2 = *planets[j];
            
            // Calculate acceleration on p1 due to p2
            Vector3D accel1 = p1.gravitationalAcceleration(p2);
            p1.addAcceleration(accel1);
            
            // Calculate acceleration on p2 due to p1 (Newton's third law)
            Vector3D accel2 = p2.gravitationalAcceleration(p1);
            p2.addAcceleration(accel2);
        }
    }
}

const std::vector<std::unique_ptr<Planet>>& NBodySimulator::getPlanets() const {
    return planets;
}

Planet* NBodySimulator::getPlanet(const std::string& name) {
    for (auto& planet : planets) {
        if (planet->name == name) {
            return planet.get();
        }
    }
    return nullptr;
}

Planet* NBodySimulator::getSun() {
    return getPlanet("Sun");
}

void NBodySimulator::setTimeScale(double scale) {
    // Security: Validate input to prevent extreme values
    const double MIN_SCALE = 0.01;  // 1/100x speed
    const double MAX_SCALE = 100.0; // 100x speed
    
    if (scale < MIN_SCALE || scale > MAX_SCALE) {
        throw std::invalid_argument("Time scale out of range [" + 
                                  std::to_string(MIN_SCALE) + ", " + 
                                  std::to_string(MAX_SCALE) + "]");
    }
    
    timeScale = scale;
}

double NBodySimulator::getTimeScale() const {
    return timeScale;
}

double NBodySimulator::calculateTotalEnergy() const {
    double totalEnergy = 0.0;
    
    // Kinetic energy of all planets
    for (const auto& planet : planets) {
        totalEnergy += planet->kineticEnergy();
    }
    
    // Potential energy between all pairs
    for (size_t i = 0; i < planets.size(); ++i) {
        for (size_t j = i + 1; j < planets.size(); ++j) {
            totalEnergy += planets[i]->potentialEnergy(*planets[j]);
        }
    }
    
    return totalEnergy;
}

Vector3D NBodySimulator::calculateTotalMomentum() const {
    Vector3D totalMomentum;
    for (const auto& planet : planets) {
        totalMomentum += planet->velocity * planet->mass;
    }
    return totalMomentum;
}

void NBodySimulator::reset() {
    planets.clear();
    for (auto& planet : initialState) {
        auto copy = std::make_unique<Planet>(
            planet->name,
            planet->position,
            planet->velocity,
            planet->mass,
            planet->radius,
            planet->color,
            planet->hasRings
        );
        planets.push_back(std::move(copy));
    }
}

void NBodySimulator::saveInitialState() {
    initialState.clear();
    for (auto& planet : planets) {
        auto copy = std::make_unique<Planet>(
            planet->name,
            planet->position,
            planet->velocity,
            planet->mass,
            planet->radius,
            planet->color,
            planet->hasRings
        );
        initialState.push_back(std::move(copy));
    }
}
