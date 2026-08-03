#pragma once

#include "../utils/vector3d.h"
#include "../utils/constants.h"
#include <string>
#include <vector>
#include <map>

// NASA JPL Horizons data structure for planetary orbital elements
// Data sourced from NASA JPL Horizons system and planetary fact sheets
// https://ssd.jpl.nasa.gov/horizons/
// https://nssdc.gsfc.nasa.gov/planetary/factsheet/

struct OrbitalElements {
    double semiMajorAxis;      // AU
    double eccentricity;
    double inclination;        // degrees
    double longitudeAscendingNode; // degrees
    double argumentPerihelion; // degrees
    double meanAnomaly;        // degrees
    double epoch;              // Julian Date
    double dailyMotion;        // degrees/day
    double period;             // years
};

struct PhysicalProperties {
    double mass;               // kg
    double radius;             // km
    double density;            // g/cm³
    double rotationPeriod;    // hours
    double albedo;             // geometric albedo
    Vector3D color;           // RGB color (0-1)
    std::string texturePath;   // Optional texture path
};

struct PlanetData {
    std::string name;
    std::string description;
    OrbitalElements orbital;
    PhysicalProperties physical;
    bool hasRings;
    std::vector<std::string> moons;
};

class PlanetaryData {
public:
    // Use constants from Constants namespace
    // These are kept for backward compatibility
    static const double AU;                    // Astronomical Unit in meters
    static const double G;                     // Gravitational constant m³ kg⁻¹ s⁻²
    static const double SOLAR_MASS;            // Solar mass in kg
    static const double EARTH_MASS;            // Earth mass in kg
    static const double EARTH_RADIUS;          // Earth radius in km
    
    // Initialize all planetary data
    static void initialize();
    
    // Get planet data by name
    static const PlanetData& getPlanetData(const std::string& name);
    
    // Get all planet names
    static const std::vector<std::string>& getPlanetNames();
    
    // Calculate initial position and velocity from orbital elements
    static void calculateInitialState(
        const OrbitalElements& elements,
        double& x, double& y, double& z,
        double& vx, double& vy, double& vz
    );
    
    // NASA JPL Horizons epoch (J2000.0)
    static const double J2000_EPOCH;
    
    // Get planet data map
    static const std::map<std::string, PlanetData>& getAllPlanetData();

private:
    static std::map<std::string, PlanetData> planetDataMap;
    static std::vector<std::string> planetNames;
    static bool initialized;
    
    // Initialize individual planets with NASA data
    static void initSun();
    static void initMercury();
    static void initVenus();
    static void initEarth();
    static void initMars();
    static void initJupiter();
    static void initSaturn();
    static void initUranus();
    static void initNeptune();
};
