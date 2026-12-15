#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// Moon data: JPL SSD Planetary Satellite Mean Elements (a, e, omega,
// M, i, node, epoch, reference plane) and Physical Parameters
// (GM -> mass, mean radius), with sidereal periods and small-moon
// mass/radius from NASA NSSDC satellite fact sheets. Sources:
//   https://ssd.jpl.nasa.gov/sats/elem/sep.html
//   https://ssd.jpl.nasa.gov/sats/phys_par/sep.html
//   https://nssdc.gsfc.nasa.gov/planetary/factsheet/ (satellite sheets)
// JPL warns mean elements are a precessing-ellipse fit, not an
// ephemeris: expect degree-level phase accuracy. Some small-moon
// masses are estimates (Uranus inner moons from radius at
// 1300 kg/m^3; Callirrhoe order-of-magnitude) and are flagged in
// the README moon table. Inclusion criteria: every moon of the
// eight planets with published mean elements and a measured or
// estimable mass/radius in the sources above (62 moons). The
// hundreds of tiny irregulars discovered in recent surveys, most
// without reliable elements/masses, are excluded and documented
// as such in the README -- "all moons" here means all with
// trustworthy data, stated plainly rather than faked.

#include "../utils/vector3d.h"
#include "planetary_data.h"  // StateVector

#include <string>
#include <vector>

enum class MoonPlane { Ecliptic = 0, ParentEquator = 1, Laplace = 2 };

struct MoonData {
    const char* name;
    const char* parent;
    double massKg;
    double radiusKm;
    double semiMajorAxisKm;   // parent-relative
    double periodDays;        // sidereal, positive; retrograde via i>90
    double eccentricity;
    double inclinationDeg;    // to `plane`
    MoonPlane plane;
    double argPeriapsisDeg;   // omega at epoch
    double meanAnomalyDeg;    // M0 at epoch
    double nodeDeg;           // Omega at epoch
    double epochJd;           // TDB (J2000, or 2020/2025 for two groups)
    unsigned colourRgb;       // suggested display colour, sRGB
};

class MoonDataSet {
public:
    static const std::vector<MoonData>& all();
    static std::vector<const MoonData*> forParent(const std::string& parent);

    // Parent-relative ecliptic J2000 state at a Julian Date.
    // Mean anomaly propagated with the sidereal period; Kepler
    // solved; two-body velocity for mu = G*(M_parent + m_moon).
    // Equatorial/Laplace elements are oriented with the parent's
    // IAU pole direction (approximate node reference; degree-level
    // orientation accuracy, consistent with mean elements).
    static StateVector relativeStateAt(const MoonData& moon,
                                       double parentMassKg,
                                       double julianDate);
};
