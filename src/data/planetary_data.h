#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// Real planetary data.
//
// Orbital elements are the JPL Keplerian elements and rates of
// Standish & Williams (1992), Table 1, as published by NASA JPL at
// https://ssd.jpl.nasa.gov/planets/approx_pos.html -- mean elements
// with respect to the mean ecliptic and equinox of J2000, valid
// 1800 AD to 2050 AD. JPL's nominal position errors for this
// approximation over that interval range from ~1,000 km (Mercury)
// to ~1.5 million km (Saturn) in heliocentric distance, and up to
// 600 arcseconds in longitude for Saturn. That is the accuracy
// ceiling of the initial conditions here; this program is not an
// ephemeris and must not be used for navigation or pointing.
//
// "Earth" uses the Earth/Moon barycentre (EM Bary) elements, as JPL
// publishes them. Luna is simulated as a separate body (see
// moon_data.h); Earth and Luna are distributed about the EM Bary
// state by mass. Other planets likewise carry their moon systems
// distributed about the planet-system barycentre state.
//
// Masses and mean radii are NASA planetary fact sheet values
// (https://nssdc.gsfc.nasa.gov/planetary/factsheet/).

#include "../utils/vector3d.h"

#include <string>
#include <string_view>
#include <vector>

// Keplerian elements at J2000 plus linear rates per Julian century.
struct OrbitalElements {
    double semiMajorAxisAu;
    double semiMajorAxisRate;        // AU / century
    double eccentricity;
    double eccentricityRate;         // / century
    double inclinationDeg;
    double inclinationRate;          // deg / century
    double meanLongitudeDeg;
    double meanLongitudeRate;        // deg / century
    double longitudePerihelionDeg;   // varpi
    double longitudePerihelionRate;  // deg / century
    double longitudeNodeDeg;         // Omega
    double longitudeNodeRate;        // deg / century
};

struct PlanetData {
    std::string name;
    std::string description;
    OrbitalElements orbital;  // meaningless for the Sun (all zero)
    double massKg;
    double meanRadiusKm;
    Vector3D color;  // display colour, linear RGB 0..1
    bool hasRings;   // display only
};

struct StateVector {
    Vector3D position;  // metres, heliocentric ecliptic J2000
    Vector3D velocity;  // metres per second
};

class PlanetaryData {
public:
    // Sun first, then Mercury..Neptune in order.
    static const std::vector<PlanetData>& all();
    static const PlanetData& get(std::string_view name);

    // Heliocentric ecliptic J2000 state of a planet at a Julian Date
    // (TT/TDB; the UTC-TT offset of ~69 s is far below the accuracy
    // of the elements and is ignored). Elements are propagated from
    // J2000 with their linear rates, Kepler's equation is solved by
    // Newton iteration, and velocity is the exact two-body velocity
    // for mu = G * (M_sun + m_planet).
    static StateVector stateAt(const PlanetData& planet, double julianDate);

    // Solve Kepler's equation M = E - e sin E (radians).
    static double solveKepler(double meanAnomalyRad, double eccentricity);

    // Julian Date for a UTC calendar date/time (proleptic Gregorian).
    static double julianDate(int year, int month, int day,
                             double hourUtc = 0.0);
    // Julian Date now (system clock, treated as UTC).
    static double julianDateNow();
    // Calendar date (UTC) for a Julian Date, for display.
    static void calendarFromJulian(double jd, int& year, int& month,
                                   int& day, double& hourUtc);
};
