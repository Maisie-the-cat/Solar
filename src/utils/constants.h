#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// Physical constants. SI units throughout the physics core:
// metres, kilograms, seconds. Angles in degrees only at the
// orbital-elements boundary; radians internally.

#include <cstddef>

namespace Constants {

// CODATA 2018 gravitational constant, m^3 kg^-1 s^-2.
inline constexpr double G = 6.67430e-11;
// Astronomical unit, exact by IAU 2012 definition, metres.
inline constexpr double AU = 149597870700.0;
// Nominal solar mass (IAU 2015 nominal conversion), kg.
inline constexpr double SOLAR_MASS = 1.98847e30;
// Earth mass (NASA planetary fact sheet), kg.
inline constexpr double EARTH_MASS = 5.9722e24;

// Plummer softening length, metres (1,000 km). This only regularises
// the force at separations far below any planetary orbital distance;
// at 1 AU its effect on the acceleration is of order (eps/r)^2,
// roughly 4e-17 relative, i.e. utterly negligible for planet-planet
// gravity. It exists so a hypothetical exact overlap cannot produce
// a singularity.
inline constexpr double SOFTENING_EPSILON = 1.0e6;

// Hard cap on body count. The force loop is O(N^2); this bounds the
// work a caller can ask for. Enforced by NBodySimulator::addBody.
inline constexpr std::size_t MAX_BODIES = 1000;

inline constexpr double SECONDS_PER_DAY = 86400.0;
inline constexpr double DAYS_PER_JULIAN_YEAR = 365.25;
inline constexpr double SECONDS_PER_JULIAN_YEAR =
    SECONDS_PER_DAY * DAYS_PER_JULIAN_YEAR;

// Julian Date of the J2000.0 epoch (2000-01-01 12:00 TT).
inline constexpr double J2000_JD = 2451545.0;

}  // namespace Constants
