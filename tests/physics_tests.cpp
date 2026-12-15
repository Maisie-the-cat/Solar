// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// Known-answer physics tests. No test framework: each check prints
// PASS/FAIL and the process exits non-zero if any fail, so CTest and
// CI can gate on it directly.

#include "../src/data/planetary_data.h"
#include "../src/physics/nbody.h"
#include "../src/utils/constants.h"
#include "../src/utils/matrix4x4.h"

#include <cmath>
#include <iostream>
#include <string>

namespace {
int failures = 0;

void check(bool ok, const std::string& name, const std::string& detail = "") {
    std::cout << (ok ? "PASS  " : "FAIL  ") << name;
    if (!detail.empty()) std::cout << "  [" << detail << ']';
    std::cout << '\n';
    if (!ok) ++failures;
}

bool near(double value, double expected, double relTol) {
    return std::abs(value - expected) <= relTol * std::abs(expected);
}

std::string num(double v) { return std::to_string(v); }

void testEarthSolarGravity() {
    Planet sun{"Sun", {0, 0, 0}, {0, 0, 0}, Constants::SOLAR_MASS,
               695700, {1, 1, 1}};
    Planet earth{"Earth", {Constants::AU, 0, 0}, {0, 0, 0},
                 Constants::EARTH_MASS, 6371, {0, 0, 1}};
    const Vector3D a = earth.gravitationalAcceleration(sun);
    // Real value: GM_sun / AU^2 = 0.005930 m/s^2.
    check(near(a.magnitude(), 0.005930, 0.002),
          "Earth solar gravity at 1 AU = 0.005930 m/s^2",
          num(a.magnitude()));
    check(a.x < 0 && std::abs(a.y) < 1e-15 && std::abs(a.z) < 1e-15,
          "gravity points toward the Sun");
}

void testPerifocalVelocityTangential() {
    // Circular orbit elements: velocity must be perpendicular to
    // position, magnitude sqrt(mu/a).
    PlanetData fake = PlanetaryData::get("Earth");
    fake.orbital = {1.0, 0, 0.0, 0, 0.0, 0, 90.0, 0, 0.0, 0, 0.0, 0};
    const StateVector s = PlanetaryData::stateAt(fake, Constants::J2000_JD);
    const double mu = Constants::G * (Constants::SOLAR_MASS + fake.massKg);
    check(near(s.position.magnitude(), Constants::AU, 1e-9),
          "circular orbit radius = a");
    check(near(s.velocity.magnitude(), std::sqrt(mu / Constants::AU), 1e-9),
          "circular orbit speed = sqrt(mu/a) (~29.78 km/s)",
          num(s.velocity.magnitude() / 1000.0) + " km/s");
    check(std::abs(s.position.dot(s.velocity)) <
              1e-6 * s.position.magnitude() * s.velocity.magnitude(),
          "velocity tangential (perpendicular to position)");
}

void testEarthStateJ2000() {
    const StateVector s = PlanetaryData::stateAt(
        PlanetaryData::get("Earth"), Constants::J2000_JD);
    const double distAu = s.position.magnitude() / Constants::AU;
    const double speedKmS = s.velocity.magnitude() / 1000.0;
    // Early January: Earth is near perihelion (0.983 AU, ~30.3 km/s).
    check(distAu > 0.98 && distAu < 0.99,
          "Earth heliocentric distance at J2000 ~0.983 AU", num(distAu));
    check(speedKmS > 30.0 && speedKmS < 30.6,
          "Earth orbital speed at J2000 ~30.3 km/s", num(speedKmS));
}

void testKepler() {
    const double e = 0.20563593;  // Mercury
    for (double mDeg : {-170.0, -45.0, 0.0, 30.0, 179.0}) {
        const double m = mDeg * 3.141592653589793 / 180.0;
        const double E = PlanetaryData::solveKepler(m, e);
        check(std::abs(E - e * std::sin(E) - m) < 1e-12,
              "Kepler equation solved, M=" + num(mDeg));
    }
}

void testCircularTwoBodyPeriod() {
    NBodySimulator sim;
    const double a = Constants::AU;
    const double mSun = Constants::SOLAR_MASS;
    const double mEarth = Constants::EARTH_MASS;
    const double mu = Constants::G * (mSun + mEarth);
    const double vRel = std::sqrt(mu / a);
    // Barycentric circular orbit.
    Planet sun{"Sun", {-a * mEarth / (mSun + mEarth), 0, 0},
               {0, -vRel * mEarth / (mSun + mEarth), 0}, mSun, 695700,
               {1, 1, 1}};
    Planet earth{"Earth", {a * mSun / (mSun + mEarth), 0, 0},
                 {0, vRel * mSun / (mSun + mEarth), 0}, mEarth, 6371,
                 {0, 0, 1}};
    sim.addBody(sun);
    sim.addBody(earth);
    const double period = 2 * 3.141592653589793 * std::sqrt(a * a * a / mu);
    check(near(period / Constants::SECONDS_PER_DAY, 365.256, 0.01),
          "Kepler period at 1 AU = 365.256 days",
          num(period / Constants::SECONDS_PER_DAY));
    const Vector3D start = sim.bodies()[1].position;
    sim.advance(period);
    const double drift = (sim.bodies()[1].position - start).magnitude();
    check(drift < 0.001 * a, "Earth returns to start after one period",
          "drift " + num(drift / 1000.0) + " km");
}

void testSolarSystemConservation() {
    NBodySimulator sim;
    sim.initializeSolarSystem(Constants::J2000_JD);
    check(sim.bodies().size() == 9, "solar system has 9 bodies");
    const double p0 = sim.totalMomentum().magnitude();
    // Barycentric frame: momentum zero to numerical precision
    // relative to a typical planetary momentum (~1e29 kg m/s).
    check(p0 < 1e18, "barycentric total momentum ~ 0", num(p0));
    const double e0 = sim.totalEnergy();
    const Vector3D l0 = sim.totalAngularMomentum();
    const Planet* earth0 = sim.find("Earth");
    const Vector3D earthStart = earth0->position;
    sim.advance(Constants::SECONDS_PER_JULIAN_YEAR);
    const double e1 = sim.totalEnergy();
    check(std::abs((e1 - e0) / e0) < 1e-7,
          "total energy conserved over 1 year (rel. drift < 1e-7)",
          num((e1 - e0) / e0));
    const Vector3D l1 = sim.totalAngularMomentum();
    check((l1 - l0).magnitude() / l0.magnitude() < 1e-9,
          "angular momentum conserved over 1 year");
    const Planet* earth1 = sim.find("Earth");
    const double earthDrift =
        (earth1->position - earthStart).magnitude() / Constants::AU;
    check(earthDrift < 0.05,
          "Earth back near start after 1 Julian year",
          num(earthDrift) + " AU");
    const Planet* mercury = sim.find("Mercury");
    const double mercuryAu =
        (mercury->position - sim.bodies()[0].position).magnitude() /
        Constants::AU;
    check(mercuryAu > 0.30 && mercuryAu < 0.47,
          "Mercury still in its orbit after 1 year", num(mercuryAu));
}

void testMercuryPeriod() {
    // Propagate elements: mean longitude rate gives the period.
    const PlanetData& mercury = PlanetaryData::get("Mercury");
    const double periodDays = 360.0 / (mercury.orbital.meanLongitudeRate /
                                       36525.0);
    check(near(periodDays, 87.969, 0.005),
          "Mercury orbital period = 87.969 days", num(periodDays));
    const PlanetData& neptune = PlanetaryData::get("Neptune");
    const double neptuneYears = 360.0 / (neptune.orbital.meanLongitudeRate /
                                         100.0);
    check(near(neptuneYears, 164.8, 0.01),
          "Neptune orbital period = 164.8 years", num(neptuneYears));
}

void testValidation() {
    NBodySimulator sim;
    sim.initializeSolarSystem(Constants::J2000_JD);
    bool threw = false;
    try { sim.advance(std::nan("")); } catch (const std::invalid_argument&) { threw = true; }
    check(threw, "advance(NaN) rejected");
    threw = false;
    try { sim.step(0.0); } catch (const std::invalid_argument&) { threw = true; }
    check(threw, "step(0) rejected");
    threw = false;
    try { sim.setMaxStepSeconds(-1.0); } catch (const std::invalid_argument&) { threw = true; }
    check(threw, "negative max step rejected");

    NBodySimulator crowded;
    threw = false;
    try {
        for (std::size_t i = 0; i <= NBodySimulator::MAX_BODIES; ++i) {
            crowded.addBody(Planet{"x", {static_cast<double>(i) * 1e9, 0, 0},
                                   {0, 0, 0}, 1e20, 1, {1, 1, 1}});
        }
    } catch (const std::length_error&) { threw = true; }
    check(threw, "MAX_BODIES enforced");
}

void testReverseTime() {
    NBodySimulator sim;
    sim.initializeSolarSystem(Constants::J2000_JD);
    const Vector3D start = sim.find("Mars")->position;
    sim.advance(90 * Constants::SECONDS_PER_DAY);
    sim.advance(-90 * Constants::SECONDS_PER_DAY);
    const double drift =
        (sim.find("Mars")->position - start).magnitude() / 1000.0;
    check(drift < 1.0, "leapfrog time-reversible over 90 days",
          "drift " + num(drift) + " km");
}

void testDateConversion() {
    check(near(PlanetaryData::julianDate(2000, 1, 1, 12.0),
               Constants::J2000_JD, 1e-12),
          "JD(2000-01-01 12:00 UTC) = 2451545.0");
    int y, mo, d;
    double h;
    PlanetaryData::calendarFromJulian(
        PlanetaryData::julianDate(2026, 12, 15, 11.5), y, mo, d, h);
    check(y == 2026 && mo == 12 && d == 15 && near(h, 11.5, 1e-9),
          "calendar <-> Julian round trip");
}

void testProjection() {
    // Vulkan clip space: a point straight ahead must land at NDC
    // x=0, y=0, depth in (0,1); a point above the axis must have
    // negative NDC y (y down in the framebuffer).
    const Matrix4x4 view = Matrix4x4::lookAt({0, 0, 5}, {0, 0, 0}, {0, 1, 0});
    const Matrix4x4 proj = Matrix4x4::perspectiveVulkan(60, 1.5, 0.1, 100);
    const Matrix4x4 vp = proj * view;
    const Vector3D centre = vp.transformPoint({0, 0, 0});
    check(std::abs(centre.x) < 1e-12 && std::abs(centre.y) < 1e-12 &&
              centre.z > 0 && centre.z < 1,
          "Vulkan projection: centre maps to NDC origin, depth in (0,1)");
    const Vector3D above = vp.transformPoint({0, 1, 0});
    check(above.y < 0, "Vulkan projection: up is negative NDC y");
    const Vector3D right = vp.transformPoint({1, 0, 0});
    check(right.x > 0, "Vulkan projection: right is positive NDC x");
}
}  // namespace

int main() {
    testEarthSolarGravity();
    testPerifocalVelocityTangential();
    testEarthStateJ2000();
    testKepler();
    testCircularTwoBodyPeriod();
    testSolarSystemConservation();
    testMercuryPeriod();
    testValidation();
    testReverseTime();
    testDateConversion();
    testProjection();
    std::cout << (failures == 0 ? "ALL TESTS PASSED\n" : "FAILURES PRESENT\n");
    return failures == 0 ? 0 : 1;
}
