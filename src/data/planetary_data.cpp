// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "planetary_data.h"

#include "../utils/constants.h"

#include <chrono>
#include <cmath>
#include <stdexcept>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

double wrapDegrees180(double deg) {
    double d = std::fmod(deg + 180.0, 360.0);
    if (d < 0.0) d += 360.0;
    return d - 180.0;
}

// JPL Table 1 elements/rates (Standish & Williams 1992), valid
// 1800-2050. Columns: a, aDot, e, eDot, I, IDot, L, LDot,
// varpi, varpiDot, Omega, OmegaDot.
const std::vector<PlanetData>& table() {
    static const std::vector<PlanetData> data = {
        {"Sun", "G-type main-sequence star",
         {0,0,0,0,0,0,0,0,0,0,0,0},
         Constants::SOLAR_MASS, 695700.0, {1.0, 0.85, 0.35}, false},
        {"Mercury", "Smallest planet, closest to the Sun",
         {0.38709927, 0.00000037, 0.20563593, 0.00001906,
          7.00497902, -0.00594749, 252.25032350, 149472.67411175,
          77.45779628, 0.16047689, 48.33076593, -0.12534081},
         3.3011e23, 2439.7, {0.62, 0.60, 0.58}, false},
        {"Venus", "Thick CO2 atmosphere, retrograde rotation",
         {0.72333566, 0.00000390, 0.00677672, -0.00004107,
          3.39467605, -0.00078890, 181.97909950, 58517.81538729,
          131.60246718, 0.00268329, 76.67984255, -0.27769418},
         4.8675e24, 6051.8, {0.90, 0.76, 0.50}, false},
        // Earth/Moon barycentre elements; Earth mass alone (Luna is
        // simulated separately and distributed about this state).
        {"Earth", "Our home planet (elements: Earth/Moon barycentre)",
         {1.00000261, 0.00000562, 0.01671123, -0.00004392,
          -0.00001531, -0.01294668, 100.46457166, 35999.37244981,
          102.93768193, 0.32327364, 0.0, 0.0},
         5.9722e24, 6371.0, {0.20, 0.45, 0.95}, false},
        {"Mars", "The red planet",
         {1.52371034, 0.00001847, 0.09339410, 0.00007882,
          1.84969142, -0.00813131, -4.55343205, 19140.30268499,
          -23.94362959, 0.44441088, 49.55953891, -0.29257343},
         6.4171e23, 3389.5, {0.85, 0.42, 0.22}, false},
        {"Jupiter", "Largest planet, gas giant",
         {5.20288700, -0.00011607, 0.04838624, -0.00013253,
          1.30439695, -0.00183714, 34.39644051, 3034.74612775,
          14.72847983, 0.21252668, 100.47390909, 0.20469106},
         1.8982e27, 69911.0, {0.82, 0.68, 0.52}, false},
        {"Saturn", "Gas giant with a prominent ring system",
         {9.53667594, -0.00125060, 0.05386179, -0.00050991,
          2.48599187, 0.00193609, 49.95424423, 1222.49362201,
          92.59887831, -0.41897216, 113.66242448, -0.28867794},
         5.6834e26, 58232.0, {0.85, 0.74, 0.52}, true},
        {"Uranus", "Ice giant, axial tilt ~98 degrees",
         {19.18916464, -0.00196176, 0.04725744, -0.00004397,
          0.77263783, -0.00242939, 313.23810451, 428.48202785,
          170.95427630, 0.40805281, 74.01692503, 0.04240589},
         8.6810e25, 25362.0, {0.55, 0.82, 0.85}, true},
        {"Neptune", "Most distant planet, ice giant",
         {30.06992276, 0.00026291, 0.00859048, 0.00005105,
          1.77004347, 0.00035372, -55.12002969, 218.45945325,
          44.96476227, -0.32241464, 131.78422574, -0.00508664},
         1.02413e26, 24622.0, {0.25, 0.42, 0.95}, false},
    };
    return data;
}
}  // namespace

const std::vector<PlanetData>& PlanetaryData::all() { return table(); }

const PlanetData& PlanetaryData::get(std::string_view name) {
    for (const auto& p : table()) {
        if (p.name == name) return p;
    }
    throw std::out_of_range("unknown planet: " + std::string(name));
}

double PlanetaryData::solveKepler(double meanAnomalyRad, double e) {
    if (!(e >= 0.0 && e < 1.0) || !std::isfinite(meanAnomalyRad)) {
        throw std::invalid_argument("solveKepler: bad input");
    }
    // Wrap M to [-pi, pi] for fast, reliable convergence.
    double m = std::fmod(meanAnomalyRad + kPi, 2.0 * kPi);
    if (m < 0.0) m += 2.0 * kPi;
    m -= kPi;
    double E = m + e * std::sin(m);
    for (int iter = 0; iter < 50; ++iter) {
        const double delta = (m - (E - e * std::sin(E))) /
                             (1.0 - e * std::cos(E));
        E += delta;
        if (std::abs(delta) < 1e-13) break;
    }
    return E;
}

StateVector PlanetaryData::stateAt(const PlanetData& planet,
                                   double julianDate) {
    const OrbitalElements& el = planet.orbital;
    if (!(el.semiMajorAxisAu > 0.0) || !std::isfinite(julianDate)) {
        throw std::invalid_argument(
            "stateAt: planet has no orbit (the Sun?) or bad date");
    }
    const double T = (julianDate - Constants::J2000_JD) / 36525.0;
    const double aAu = el.semiMajorAxisAu + el.semiMajorAxisRate * T;
    const double e = el.eccentricity + el.eccentricityRate * T;
    const double incl = (el.inclinationDeg + el.inclinationRate * T) * kDegToRad;
    const double meanLong = el.meanLongitudeDeg + el.meanLongitudeRate * T;
    const double varpi = el.longitudePerihelionDeg +
                         el.longitudePerihelionRate * T;
    const double node = (el.longitudeNodeDeg + el.longitudeNodeRate * T) *
                        kDegToRad;
    const double argPeri = (varpi - (el.longitudeNodeDeg +
                                     el.longitudeNodeRate * T)) * kDegToRad;
    const double meanAnomaly =
        wrapDegrees180(meanLong - varpi) * kDegToRad;

    const double E = solveKepler(meanAnomaly, e);
    const double cosE = std::cos(E), sinE = std::sin(E);
    const double sqrt1me2 = std::sqrt(1.0 - e * e);
    const double trueAnomaly = std::atan2(sqrt1me2 * sinE, cosE - e);

    const double a = aAu * Constants::AU;
    const double r = a * (1.0 - e * cosE);

    // Perifocal frame: x toward perihelion, y in the orbital plane
    // in the direction of motion.
    const Vector3D posPeri{r * std::cos(trueAnomaly),
                           r * std::sin(trueAnomaly), 0.0};
    // Exact two-body velocity in the perifocal frame:
    //   vx = -(mu/h) sin(nu),  vy = (mu/h) (e + cos(nu)),
    //   h = sqrt(mu * a * (1 - e^2)).
    // At perihelion (nu = 0) this is purely +y: tangential, as it
    // must be.
    const double mu = Constants::G * (Constants::SOLAR_MASS + planet.massKg);
    const double h = std::sqrt(mu * a * (1.0 - e * e));
    const Vector3D velPeri{-(mu / h) * std::sin(trueAnomaly),
                           (mu / h) * (e + std::cos(trueAnomaly)), 0.0};

    // Rotate perifocal -> ecliptic J2000:
    //   R = Rz(Omega) * Rx(I) * Rz(omega)
    const double cO = std::cos(node), sO = std::sin(node);
    const double cI = std::cos(incl), sI = std::sin(incl);
    const double cw = std::cos(argPeri), sw = std::sin(argPeri);
    auto rotate = [&](const Vector3D& v) {
        return Vector3D{
            (cO * cw - sO * cI * sw) * v.x + (-cO * sw - sO * cI * cw) * v.y,
            (sO * cw + cO * cI * sw) * v.x + (-sO * sw + cO * cI * cw) * v.y,
            (sI * sw) * v.x + (sI * cw) * v.y};
    };
    return {rotate(posPeri), rotate(velPeri)};
}

double PlanetaryData::julianDate(int year, int month, int day,
                                 double hourUtc) {
    // Fliegel & Van Flandern Gregorian calendar to Julian Day Number.
    const int a = (14 - month) / 12;
    const int y = year + 4800 - a;
    const int m = month + 12 * a - 3;
    const long jdn = day + (153L * m + 2) / 5 + 365L * y + y / 4 -
                     y / 100 + y / 400 - 32045;
    // JDN is the Julian Date at noon; subtract half a day for 00:00.
    return static_cast<double>(jdn) - 0.5 + hourUtc / 24.0;
}

double PlanetaryData::julianDateNow() {
    const auto now = std::chrono::system_clock::now();
    const double unixSeconds =
        std::chrono::duration<double>(now.time_since_epoch()).count();
    // JD of the Unix epoch (1970-01-01 00:00 UTC) is 2440587.5.
    return 2440587.5 + unixSeconds / Constants::SECONDS_PER_DAY;
}

void PlanetaryData::calendarFromJulian(double jd, int& year, int& month,
                                       int& day, double& hourUtc) {
    // Richards' algorithm (generic, F = J + 1401 for Gregorian).
    const long j = static_cast<long>(std::floor(jd + 0.5));
    hourUtc = (jd + 0.5 - static_cast<double>(j)) * 24.0;
    const long f = j + 1401 + (((4 * j + 274277) / 146097) * 3) / 4 - 38;
    const long e = 4 * f + 3;
    const long g = (e % 1461) / 4;
    const long h = 5 * g + 2;
    day = static_cast<int>((h % 153) / 5 + 1);
    month = static_cast<int>(((h / 153 + 2) % 12) + 1);
    year = static_cast<int>(e / 1461 - 4716 + (12 + 2 - month) / 12);
}
