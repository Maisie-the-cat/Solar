#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.

#include "planet.h"

#include <cstddef>
#include <string>
#include <vector>

// Newtonian N-body integrator.
//
// Integration scheme: kick-drift-kick leapfrog (second order,
// symplectic, time-reversible). Accelerations are cached between
// steps, so each step costs exactly one force evaluation. Each
// pair interaction is evaluated once and applied to both bodies
// with Newton's third law.
//
// Initial conditions for the solar system come from JPL Keplerian
// elements propagated to the requested epoch (see PlanetaryData),
// then shifted into the barycentric frame: total momentum is zero
// and the centre of mass sits at the origin, so the Sun moves
// around the barycentre as it really does instead of being pinned.
//
// The default maximum internal step is 5 minutes. The fastest
// moons (Naiad/Metis, period ~0.294 days) then get ~85 steps per
// orbit and Mercury ~25,000; leapfrog energy error stays bounded.
// advance() subdivides any requested interval accordingly, in
// either time direction. With 71 bodies the pair loop is 2,485
// interactions per step, so a simulated year is ~10^5 steps and
// a few seconds of CPU; the GUI caps per-tick advance so the
// frame rate, not the requested speed, is the limit at high
// time scales.
class NBodySimulator {
public:
    static constexpr std::size_t MAX_BODIES = 1000;
    static constexpr double DEFAULT_MAX_STEP_SECONDS = 300.0;

    NBodySimulator() = default;

    // Build Sun + 8 planets + 62 moons at the given Julian Date
    // epoch (moons can be omitted for planet-only runs).
    void initializeSolarSystem(double epochJulianDate,
                               bool includeMoons = true);
    // Build at the current date/time.
    void initializeSolarSystemNow();

    // Add a body. Throws std::length_error past MAX_BODIES and
    // std::invalid_argument for non-finite state or mass <= 0.
    void addBody(Planet body);
    void clear();

    // Advance simulated time by `simSeconds` (may be negative to
    // run backwards; leapfrog is time-reversible). Subdivided into
    // steps of at most maxStepSeconds(). Throws on NaN/inf and on
    // intervals whose step count would overflow.
    void advance(double simSeconds);

    // One raw leapfrog step of exactly dt seconds (either sign).
    // Callers wanting accuracy should use advance().
    void step(double dt);

    const std::vector<Planet>& bodies() const { return bodies_; }
    const Planet* find(const std::string& name) const;

    double epochJulianDate() const { return epochJd_; }
    // Simulated seconds elapsed since the epoch (negative if the
    // simulation has been run backwards past it).
    double elapsedSeconds() const { return elapsed_; }
    double currentJulianDate() const {
        return epochJd_ + elapsed_ / 86400.0;
    }

    void setMaxStepSeconds(double seconds);
    double maxStepSeconds() const { return maxStep_; }

    double totalEnergy() const;        // joules, softened potential
    Vector3D totalMomentum() const;    // kg m/s
    Vector3D totalAngularMomentum() const;  // kg m^2/s, about origin

    // Restore the state captured by initializeSolarSystem().
    void reset();

private:
    void computeAccelerations();
    void ensureAccelerations();

    std::vector<Planet> bodies_;
    std::vector<Planet> initial_;
    double epochJd_ = 2451545.0;
    double elapsed_ = 0.0;
    double maxStep_ = DEFAULT_MAX_STEP_SECONDS;
    bool accelerationsValid_ = false;
};
