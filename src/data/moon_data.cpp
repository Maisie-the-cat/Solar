// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "moon_data.h"

#include "../utils/constants.h"

#include <cmath>
#include <stdexcept>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;

// Columns: name, parent, mass kg, radius km, a km, period d, e,
// i deg, plane (0 ecliptic, 1 equator, 2 Laplace), omega deg,
// M0 deg, node deg, epoch JD, colour.
const std::vector<MoonData>& table() {
    static const std::vector<MoonData> data = {
        {"Luna", "Earth", 7.346e+22, 1737.4, 384400.0, 27.321661, 0.0554, 5.16, MoonPlane::Ecliptic, 318.15, 135.27, 125.08, 2451545.0, 0xB8B4AE},
        {"Phobos", "Mars", 1.062e+16, 11.08, 9375.0, 0.31891, 0.015, 1.1, MoonPlane::Laplace, 216.3, 189.7, 169.2, 2451545.0, 0x8A7360},
        {"Deimos", "Mars", 1.441e+15, 6.2, 23457.0, 1.26244, 0, 1.8, MoonPlane::Laplace, 0, 205, 54.3, 2451545.0, 0x9A8878},
        {"Metis", "Jupiter", 3.746e+16, 21.5, 128000.0, 0.294779, 0, 0, MoonPlane::Laplace, 0, 166, 0, 2451545.0, 0x7A6A5E},
        {"Adrastea", "Jupiter", 2.098e+15, 8.2, 129000.0, 0.29826, 0, 0, MoonPlane::Laplace, 0, 214.5, 0, 2451545.0, 0x8A7A6A},
        {"Amalthea", "Jupiter", 2.466e+18, 83.5, 181400.0, 0.498179, 0.003, 0.4, MoonPlane::Laplace, 180.1, 310.6, 282.9, 2451545.0, 0xA85F45},
        {"Thebe", "Jupiter", 4.517e+17, 49.3, 221900.0, 0.6745, 0.018, 1.1, MoonPlane::Laplace, 26.6, 182.1, 340.4, 2451545.0, 0x7D6B5A},
        {"Io", "Jupiter", 8.930e+22, 1821.49, 421800.0, 1.769138, 0.004, 0, MoonPlane::Laplace, 49.1, 330.9, 0, 2451545.0, 0xE3C565},
        {"Europa", "Jupiter", 4.799e+22, 1560.8, 671100.0, 3.551181, 0.009, 0.5, MoonPlane::Laplace, 45, 345.4, 184, 2451545.0, 0xD8C9B0},
        {"Ganymede", "Jupiter", 1.481e+23, 2631.2, 1070400.0, 7.154553, 0.001, 0.2, MoonPlane::Laplace, 198.3, 324.8, 58.5, 2451545.0, 0x9A8B7A},
        {"Callisto", "Jupiter", 1.076e+23, 2410.3, 1882700.0, 16.689017, 0.007, 0.3, MoonPlane::Laplace, 43.8, 87.4, 309.1, 2451545.0, 0x6E6258},
        {"Leda", "Jupiter", 6.000e+15, 9, 11145200.0, 240.92, 0.162, 28.2, MoonPlane::Ecliptic, 271.3, 232.6, 216.9, 2451545.0, 0x6B5D52},
        {"Himalia", "Jupiter", 2.271e+18, 85, 11439000.0, 250.5662, 0.16, 28.4, MoonPlane::Ecliptic, 321.1, 78.3, 64.2, 2451545.0, 0x7A6A58},
        {"Lysithea", "Jupiter", 8.000e+16, 12, 11699100.0, 259.22, 0.117, 27.7, MoonPlane::Ecliptic, 48.3, 328.5, 9.2, 2451545.0, 0x6B5D52},
        {"Elara", "Jupiter", 8.000e+17, 40, 11710700.0, 259.6528, 0.212, 27.8, MoonPlane::Ecliptic, 129.9, 346.9, 112.8, 2451545.0, 0x756557},
        {"Ananke", "Jupiter", 4.000e+16, 14, 21029500.0, 629.77, 0.238, 147.6, MoonPlane::Ecliptic, 78.8, 271.7, 13.7, 2451545.0, 0x6E5F55},
        {"Carme", "Jupiter", 1.000e+17, 23, 23139200.0, 734.17, 0.261, 164.6, MoonPlane::Ecliptic, 6.5, 259.5, 115.5, 2451545.0, 0x7D6658},
        {"Pasiphae", "Jupiter", 3.000e+17, 29, 23463200.0, 743.63, 0.412, 148.3, MoonPlane::Ecliptic, 172.8, 279.3, 315.7, 2451545.0, 0x8A6F5E},
        {"Sinope", "Jupiter", 8.000e+16, 19, 23679300.0, 758.89, 0.262, 157.3, MoonPlane::Ecliptic, 354.3, 157.4, 308, 2451545.0, 0x7A5F52},
        {"Callirrhoe", "Jupiter", 1.000e+15, 4.8, 23789400.0, 758.82, 0.29, 144.9, MoonPlane::Ecliptic, 13.5, 117.9, 278.2, 2451545.0, 0x8A6552},
        {"Pan", "Saturn", 4.195e+15, 14, 133600.0, 0.575, 0, 0, MoonPlane::Laplace, 0, 146.6, 0, 2451545.0, 0xCFC4B0},
        {"Daphnis", "Saturn", 1.000e+14, 3.9, 136500.0, 0.594, 0, 0, MoonPlane::Laplace, 0, 153.6, 0, 2451545.0, 0xCFC4B0},
        {"Atlas", "Saturn", 5.544e+15, 15.1, 137700.0, 0.6019, 0.001, 0, MoonPlane::Laplace, 82.3, 289.1, 0, 2451545.0, 0xD8CCB8},
        {"Prometheus", "Saturn", 1.605e+17, 43.1, 139400.0, 0.613, 0.002, 0, MoonPlane::Laplace, 341.9, 135.4, 0, 2451545.0, 0xC9BBA6},
        {"Pandora", "Saturn", 1.387e+17, 40.6, 141700.0, 0.6285, 0.004, 0, MoonPlane::Laplace, 217.9, 123.9, 0, 2451545.0, 0xC4B49C},
        {"Epimetheus", "Saturn", 5.265e+17, 58.2, 151400.0, 0.6942, 0.02, 0.3, MoonPlane::Laplace, 96.3, 197.2, 189.8, 2451545.0, 0xBFB2A0},
        {"Janus", "Saturn", 1.897e+18, 89.2, 151500.0, 0.6945, 0.007, 0.2, MoonPlane::Laplace, 11.1, 111.7, 159.9, 2451545.0, 0xB8AA98},
        {"Mimas", "Saturn", 3.751e+19, 198.2, 186000.0, 0.9424218, 0.02, 1.6, MoonPlane::Laplace, 160.4, 275.3, 66.2, 2451545.0, 0xCFCBC2},
        {"Enceladus", "Saturn", 1.080e+20, 252.1, 238400.0, 1.370218, 0.005, 0, MoonPlane::Laplace, 119.5, 57, 0, 2451545.0, 0xF2F5F5},
        {"Tethys", "Saturn", 6.175e+20, 531.1, 295000.0, 1.887802, 0.001, 1.1, MoonPlane::Laplace, 335.3, 0, 273, 2451545.0, 0xD8D5CC},
        {"Dione", "Saturn", 1.095e+21, 561.4, 377700.0, 2.736915, 0.002, 0, MoonPlane::Laplace, 116, 212, 0, 2451545.0, 0xCFC9BE},
        {"Rhea", "Saturn", 2.306e+21, 763.5, 527200.0, 4.5175, 0.001, 0.3, MoonPlane::Laplace, 44.3, 31.5, 133.7, 2451545.0, 0xC9C4B8},
        {"Titan", "Saturn", 1.345e+23, 2574.76, 1221900.0, 15.945421, 0.029, 0.3, MoonPlane::Laplace, 78.3, 11.7, 78.6, 2451545.0, 0xD9A441},
        {"Hyperion", "Saturn", 5.551e+18, 135, 1481500.0, 21.276609, 0.105, 0.6, MoonPlane::Laplace, 214, 122.9, 87.1, 2451545.0, 0xA98F6E},
        {"Iapetus", "Saturn", 1.806e+21, 734.3, 3561700.0, 79.330183, 0.028, 7.6, MoonPlane::Laplace, 254.5, 74.8, 86.5, 2451545.0, 0x8E7F6E},
        {"Phoebe", "Saturn", 8.312e+18, 106.5, 12929400.0, 548.0, 0.164, 175.2, MoonPlane::Laplace, 240.3, 308, 192.7, 2451545.0, 0x6E625A},
        {"Cordelia", "Uranus", 4.356e+16, 20, 49755.0, 0.335034, 0, 0.2, MoonPlane::Laplace, 0, 287.4, 1.1, 2460676.5, 0x6E7276},
        {"Ophelia", "Uranus", 5.043e+16, 21, 53765.0, 0.3764, 0.011, 0.2, MoonPlane::Laplace, 19.3, 213.4, 151.6, 2460676.5, 0x6E7276},
        {"Bianca", "Uranus", 1.072e+17, 27, 59170.0, 0.434579, 0.006, 2.3, MoonPlane::Laplace, 328, 109.1, 272.5, 2460676.5, 0x767A7E},
        {"Cressida", "Uranus", 3.753e+17, 41, 61770.0, 0.46357, 0.004, 1.8, MoonPlane::Laplace, 87.9, 0.5, 308.2, 2460676.5, 0x767A7E},
        {"Desdemona", "Uranus", 2.335e+17, 35, 62663.0, 0.47365, 0.007, 3.1, MoonPlane::Laplace, 137, 230, 283.9, 2460676.5, 0x707478},
        {"Juliet", "Uranus", 8.107e+17, 53, 64362.0, 0.493065, 0.006, 3, MoonPlane::Laplace, 274.9, 319.8, 141, 2460676.5, 0x7A7E82},
        {"Portia", "Uranus", 1.868e+18, 70, 66101.0, 0.513196, 0.004, 2.7, MoonPlane::Laplace, 31.6, 310.1, 146.7, 2460676.5, 0x7E8286},
        {"Rosalind", "Uranus", 2.541e+17, 36, 69930.0, 0.55846, 0.003, 1.7, MoonPlane::Laplace, 231.8, 287.7, 330, 2460676.5, 0x767A7E},
        {"Cupid", "Uranus", 3.970e+15, 9, 74396.0, 0.6125, 0.007, 2, MoonPlane::Laplace, 168, 3.3, 31.1, 2460676.5, 0x6E7276},
        {"Belinda", "Uranus", 4.962e+17, 45, 75258.0, 0.623527, 0.002, 1.4, MoonPlane::Laplace, 58.6, 226.4, 96.2, 2460676.5, 0x7A7E82},
        {"Perdita", "Uranus", 1.196e+16, 13, 76418.0, 0.6382, 0.005, 1.6, MoonPlane::Laplace, 296.9, 168, 270.4, 2460676.5, 0x6E7276},
        {"Puck", "Uranus", 2.894e+18, 81, 86004.0, 0.761833, 0, 0.3, MoonPlane::ParentEquator, 0, 50.1, 216.1, 2451545.0, 0x8A8E92},
        {"Mab", "Uranus", 9.410e+15, 12, 97737.0, 0.9229, 0.006, 1.8, MoonPlane::Laplace, 318.6, 250.8, 307.8, 2460676.5, 0x6E7276},
        {"Miranda", "Uranus", 6.443e+19, 235.8, 129846.0, 1.413479, 0.001, 4.4, MoonPlane::ParentEquator, 154.8, 73, 100.9, 2451545.0, 0xB9C0C2},
        {"Ariel", "Uranus", 1.251e+21, 578.9, 190929.0, 2.520379, 0.001, 0, MoonPlane::ParentEquator, 9.6, 193.5, 0, 2451545.0, 0xC8CDCC},
        {"Umbriel", "Uranus", 1.275e+21, 584.7, 265986.0, 4.144176, 0.004, 0.1, MoonPlane::ParentEquator, 183.4, 253, 174.8, 2451545.0, 0x8E9296},
        {"Titania", "Uranus", 3.400e+21, 788.9, 436298.0, 8.705867, 0.002, 0.1, MoonPlane::ParentEquator, 184, 68.1, 29.5, 2451545.0, 0xB4B8B4},
        {"Oberon", "Uranus", 3.076e+21, 761.4, 583511.0, 13.463234, 0.002, 0.1, MoonPlane::ParentEquator, 132.2, 143.6, 76.8, 2451545.0, 0xA8A49C},
        {"Naiad", "Neptune", 2.000e+17, 29, 48300.0, 0.294396, 0.001, 4.7, MoonPlane::ParentEquator, 144.5, 6.1, 38.7, 2451545.0, 0x7E8288},
        {"Thalassa", "Neptune", 4.000e+17, 40, 50100.0, 0.311485, 0.001, 0.2, MoonPlane::ParentEquator, 223.6, 3, 124.7, 2451545.0, 0x82868C},
        {"Despina", "Neptune", 2.000e+18, 74, 52600.0, 0.334655, 0.001, 0, MoonPlane::ParentEquator, 182.1, 354.1, 0, 2451545.0, 0x8A8E94},
        {"Galatea", "Neptune", 4.000e+18, 79, 62000.0, 0.428745, 0.001, 0, MoonPlane::ParentEquator, 113.9, 12, 0, 2451545.0, 0x8A8E94},
        {"Larissa", "Neptune", 5.000e+18, 96, 73600.0, 0.554654, 0.001, 0.2, MoonPlane::ParentEquator, 222, 215.1, 317.4, 2451545.0, 0x94989C},
        {"Proteus", "Neptune", 5.000e+19, 208, 117700.0, 1.122315, 0.001, 0.6, MoonPlane::ParentEquator, 357.2, 297.4, 355.5, 2451545.0, 0x9AA0A4},
        {"Triton", "Neptune", 2.140e+22, 1352.6, 354800.0, 5.876854, 0, 157.3, MoonPlane::ParentEquator, 0, 63, 177.7, 2451545.0, 0xD9C2B4},
        {"Nereid", "Neptune", 3.000e+19, 170, 5513900.0, 360.13619, 0.751, 5.1, MoonPlane::Ecliptic, 296.8, 318.5, 319.5, 2458849.5, 0xA9A49C},
    };
    return data;
}

// Parent north-pole unit vector in ecliptic J2000 coordinates,
// from IAU pole RA/Dec converted through the obliquity
// (23.43928 deg). Approximate, fixed at J2000 (no precession).
Vector3D parentPoleEcliptic(const std::string& parent) {
    double raDeg = 0.0, decDeg = 90.0;
    if (parent == "Earth") { raDeg = 0.0; decDeg = 90.0; }
    else if (parent == "Mars") { raDeg = 317.681; decDeg = 52.887; }
    else if (parent == "Jupiter") { raDeg = 268.057; decDeg = 64.495; }
    else if (parent == "Saturn") { raDeg = 40.589; decDeg = 83.537; }
    else if (parent == "Uranus") { raDeg = 257.311; decDeg = -15.175; }
    else if (parent == "Neptune") { raDeg = 299.360; decDeg = 43.460; }
    else throw std::out_of_range("no pole for parent: " + parent);
    const double ra = raDeg * kDeg, dec = decDeg * kDeg;
    const Vector3D equatorial{std::cos(dec) * std::cos(ra),
                              std::cos(dec) * std::sin(ra),
                              std::sin(dec)};
    const double eps = 23.43928 * kDeg;
    // Equatorial -> ecliptic: rotate about x by +obliquity.
    return {equatorial.x,
            std::cos(eps) * equatorial.y + std::sin(eps) * equatorial.z,
            -std::sin(eps) * equatorial.y + std::cos(eps) * equatorial.z};
}
}  // namespace

const std::vector<MoonData>& MoonDataSet::all() { return table(); }

std::vector<const MoonData*> MoonDataSet::forParent(
    const std::string& parent) {
    std::vector<const MoonData*> out;
    for (const MoonData& m : table()) {
        if (parent == m.parent) out.push_back(&m);
    }
    return out;
}

StateVector MoonDataSet::relativeStateAt(const MoonData& moon,
                                         double parentMassKg,
                                         double julianDate) {
    if (!std::isfinite(julianDate) || !(parentMassKg > 0.0) ||
        !(moon.periodDays > 0.0) || !(moon.semiMajorAxisKm > 0.0) ||
        !(moon.massKg >= 0.0) || !(moon.eccentricity >= 0.0) ||
        !(moon.eccentricity < 1.0)) {
        throw std::invalid_argument("relativeStateAt: bad input");
    }
    const double meanAnomalyDeg =
        moon.meanAnomalyDeg +
        360.0 * (julianDate - moon.epochJd) / moon.periodDays;
    const double meanAnomaly = meanAnomalyDeg * kDeg;
    const double e = moon.eccentricity;
    const double E = PlanetaryData::solveKepler(meanAnomaly, e);
    const double cosE = std::cos(E), sinE = std::sin(E);
    const double trueAnomaly =
        std::atan2(std::sqrt(1.0 - e * e) * sinE, cosE - e);
    const double a = moon.semiMajorAxisKm * 1000.0;
    const double r = a * (1.0 - e * cosE);
    const Vector3D posPeri{r * std::cos(trueAnomaly),
                           r * std::sin(trueAnomaly), 0.0};
    const double mu = Constants::G * (parentMassKg + moon.massKg);
    const double h = std::sqrt(mu * a * (1.0 - e * e));
    const Vector3D velPeri{-(mu / h) * std::sin(trueAnomaly),
                           (mu / h) * (e + std::cos(trueAnomaly)), 0.0};

    // Perifocal -> reference plane: Rz(node) Rx(i) Rz(omega).
    const double node = moon.nodeDeg * kDeg;
    const double incl = moon.inclinationDeg * kDeg;
    const double omega = moon.argPeriapsisDeg * kDeg;
    const double cO = std::cos(node), sO = std::sin(node);
    const double cI = std::cos(incl), sI = std::sin(incl);
    const double cw = std::cos(omega), sw = std::sin(omega);
    auto rotatePlane = [&](const Vector3D& v) {
        return Vector3D{
            (cO * cw - sO * cI * sw) * v.x + (-cO * sw - sO * cI * cw) * v.y,
            (sO * cw + cO * cI * sw) * v.x + (-sO * sw + cO * cI * cw) * v.y,
            (sI * sw) * v.x + (sI * cw) * v.y};
    };
    Vector3D pos = rotatePlane(posPeri);
    Vector3D vel = rotatePlane(velPeri);

    if (moon.plane != MoonPlane::Ecliptic) {
        // Reference plane is the parent equator (Laplace plane
        // approximated by the equator for close moons; documented).
        // Basis: z = pole, x = ecliptic +x projected into the
        // equatorial plane, y = z cross x.
        const Vector3D zAxis = parentPoleEcliptic(moon.parent);
        Vector3D xAxis{1.0 - zAxis.x * zAxis.x, -zAxis.x * zAxis.y,
                       -zAxis.x * zAxis.z};
        const double xLen = xAxis.magnitude();
        if (xLen < 1e-9) xAxis = {0.0, 1.0, 0.0};
        else xAxis *= 1.0 / xLen;
        const Vector3D yAxis = zAxis.cross(xAxis);
        auto toEcliptic = [&](const Vector3D& v) {
            return xAxis * v.x + yAxis * v.y + zAxis * v.z;
        };
        pos = toEcliptic(pos);
        vel = toEcliptic(vel);
    }
    return {pos, vel};
}
