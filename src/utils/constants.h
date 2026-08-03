#pragma once

// Physical constants from NASA and IAU
namespace Constants {
    // Physics
    constexpr double G = 6.67430e-11;             // Gravitational constant (m³ kg⁻¹ s⁻²)
    constexpr double AU = 149597870700.0;         // Astronomical Unit (meters, IAU 2012)
    constexpr double SOLAR_MASS = 1.98847e30;     // Solar mass (kg)
    constexpr double EARTH_MASS = 5.972168e24;    // Earth mass (kg)
    constexpr double EARTH_RADIUS = 6371000.0;    // Earth radius (meters)
    
    // Simulation parameters
    constexpr double MIN_DISTANCE = 1e6;          // Minimum distance for collision avoidance (1km)
    constexpr double SOFTENING_EPSILON = 1e6;     // Softening parameter for gravitational calculations (1km)
    constexpr size_t MAX_BODIES = 1000;           // Maximum number of celestial bodies
    
    // Time
    constexpr double SECONDS_PER_DAY = 86400.0;    // Seconds in a day
    constexpr double SECONDS_PER_YEAR = 31557600.0; // Seconds in a year (365.25 days)
    constexpr double DAYS_PER_YEAR = 365.25;        // Days in a year
    
    // Rendering
    constexpr double NEAR_PLANE = 0.1;           // Near clipping plane (AU)
    constexpr double FAR_PLANE = 1000.0;          // Far clipping plane (AU)
    constexpr double DEFAULT_FOV = 45.0;         // Default field of view (degrees)
    
    // Numerical precision
    constexpr double EPSILON = 1e-12;            // Floating point comparison epsilon
    constexpr int MAX_ITERATIONS = 100;           // Maximum iterations for numerical methods
    
    // Camera
    constexpr double DEFAULT_FOLLOW_DISTANCE = 5.0 * AU;  // Default follow camera distance
    constexpr double DEFAULT_TOP_DOWN_HEIGHT = 100.0 * AU; // Default top-down camera height
    constexpr double CAMERA_MOVE_SPEED = 1e7;     // Camera movement speed (m/s)
    constexpr double CAMERA_ROTATE_SPEED = 2.0;   // Camera rotation speed (degrees/ms)
}