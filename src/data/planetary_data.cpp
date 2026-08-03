#include "planetary_data.h"
#include "../utils/vector3d.h"
#include <cmath>
#include <map>
#include <vector>

// Static members initialization
std::map<std::string, PlanetData> PlanetaryData::planetDataMap;
std::vector<std::string> PlanetaryData::planetNames;
bool PlanetaryData::initialized = false;

// Constants from NASA
const double PlanetaryData::AU = 149597870700.0; // meters (IAU 2012)
const double PlanetaryData::G = 6.67430e-11;     // m³ kg⁻¹ s⁻² (CODATA 2018)
const double PlanetaryData::SOLAR_MASS = 1.98847e30; // kg
const double PlanetaryData::EARTH_MASS = 5.972168e24; // kg
const double PlanetaryData::EARTH_RADIUS = 6371.0; // km
const double PlanetaryData::J2000_EPOCH = 2451545.0; // Julian Date

// NASA JPL Horizons orbital elements for J2000.0 epoch
// Source: https://ssd.jpl.nasa.gov/horizons/
// Values are mean orbital elements relative to the Sun

void PlanetaryData::initialize() {
    if (initialized) return;
    
    initSun();
    initMercury();
    initVenus();
    initEarth();
    initMars();
    initJupiter();
    initSaturn();
    initUranus();
    initNeptune();
    
    // Build planet names list (excluding Sun for simulation purposes)
    planetNames = {
        "Mercury", "Venus", "Earth", "Mars", 
        "Jupiter", "Saturn", "Uranus", "Neptune"
    };
    
    initialized = true;
}

void PlanetaryData::initSun() {
    PlanetData sun;
    sun.name = "Sun";
    sun.description = "Our star - a G-type main-sequence star";
    
    // Sun doesn't orbit, it's the central body
    sun.orbital = {0, 0, 0, 0, 0, 0, J2000_EPOCH, 0, 0};
    
    // Physical properties from NASA fact sheets
    sun.physical.mass = SOLAR_MASS; // kg
    sun.physical.radius = 696340.0; // km (NASA average)
    sun.physical.density = 1.408; // g/cm³
    sun.physical.rotationPeriod = 609.12; // hours (sidereal at equator)
    sun.physical.albedo = 0.0; // Not applicable for Sun
    sun.physical.color = Vector3D(1.0, 0.9, 0.0); // Yellow-white
    sun.physical.texturePath = "textures/sun.jpg";
    
    sun.hasRings = false;
    sun.moons = {};
    
    planetDataMap["Sun"] = sun;
}

void PlanetaryData::initMercury() {
    PlanetData mercury;
    mercury.name = "Mercury";
    mercury.description = "Smallest planet, closest to the Sun";
    
    // NASA JPL Horizons orbital elements (J2000.0)
    // Source: https://ssd.jpl.nasa.gov/horizons/
    mercury.orbital.semiMajorAxis = 0.38709893; // AU
    mercury.orbital.eccentricity = 0.20563069;
    mercury.orbital.inclination = 7.00487; // degrees
    mercury.orbital.longitudeAscendingNode = 48.33167; // degrees
    mercury.orbital.argumentPerihelion = 29.12428; // degrees
    mercury.orbital.meanAnomaly = 174.79588; // degrees
    mercury.orbital.epoch = J2000_EPOCH;
    mercury.orbital.dailyMotion = 4.092335; // degrees/day
    mercury.orbital.period = 0.2408467; // years
    
    // Physical properties from NASA Mercury fact sheet
    // https://nssdc.gsfc.nasa.gov/planetary/factsheet/mercuryfact.html
    mercury.physical.mass = 3.30104e23; // kg
    mercury.physical.radius = 2439.7; // km (equatorial)
    mercury.physical.density = 5.427; // g/cm³
    mercury.physical.rotationPeriod = 1407.6; // hours (58.646 days)
    mercury.physical.albedo = 0.106; // geometric albedo
    mercury.physical.color = Vector3D(0.7, 0.7, 0.7); // Gray
    mercury.physical.texturePath = "textures/mercury.jpg";
    
    mercury.hasRings = false;
    mercury.moons = {};
    
    planetDataMap["Mercury"] = mercury;
}

void PlanetaryData::initVenus() {
    PlanetData venus;
    venus.name = "Venus";
    venus.description = "Earth's sister planet, thick CO2 atmosphere";
    
    // NASA JPL Horizons orbital elements (J2000.0)
    venus.orbital.semiMajorAxis = 0.72333199; // AU
    venus.orbital.eccentricity = 0.00677323;
    venus.orbital.inclination = 3.39471; // degrees
    venus.orbital.longitudeAscendingNode = 76.68069; // degrees
    venus.orbital.argumentPerihelion = 54.85229; // degrees
    venus.orbital.meanAnomaly = 50.41672; // degrees
    venus.orbital.epoch = J2000_EPOCH;
    venus.orbital.dailyMotion = 1.602130; // degrees/day
    venus.orbital.period = 0.61519726; // years
    
    // Physical properties from NASA Venus fact sheet
    // https://nssdc.gsfc.nasa.gov/planetary/factsheet/venusfact.html
    venus.physical.mass = 4.86732e24; // kg
    venus.physical.radius = 6051.8; // km (equatorial)
    venus.physical.density = 5.243; // g/cm³
    venus.physical.rotationPeriod = -5832.5; // hours (243 days, retrograde)
    venus.physical.albedo = 0.65; // geometric albedo (very reflective clouds)
    venus.physical.color = Vector3D(0.9, 0.8, 0.6); // Yellowish-white
    venus.physical.texturePath = "textures/venus.jpg";
    
    venus.hasRings = false;
    venus.moons = {};
    
    planetDataMap["Venus"] = venus;
}

void PlanetaryData::initEarth() {
    PlanetData earth;
    earth.name = "Earth";
    earth.description = "Our home planet";
    
    // NASA JPL Horizons orbital elements (J2000.0)
    earth.orbital.semiMajorAxis = 1.000001018; // AU
    earth.orbital.eccentricity = 0.01671022;
    earth.orbital.inclination = 0.00005; // degrees (very close to ecliptic)
    earth.orbital.longitudeAscendingNode = -11.26064; // degrees
    earth.orbital.argumentPerihelion = 102.9372; // degrees
    earth.orbital.meanAnomaly = 357.5291; // degrees
    earth.orbital.epoch = J2000_EPOCH;
    earth.orbital.dailyMotion = 0.985609; // degrees/day
    earth.orbital.period = 1.0000174; // years
    
    // Physical properties from NASA Earth fact sheet
    // https://nssdc.gsfc.nasa.gov/planetary/factsheet/earthfact.html
    earth.physical.mass = EARTH_MASS; // kg
    earth.physical.radius = EARTH_RADIUS; // km (equatorial)
    earth.physical.density = 5.514; // g/cm³
    earth.physical.rotationPeriod = 23.9345; // hours (sidereal)
    earth.physical.albedo = 0.367; // geometric albedo
    earth.physical.color = Vector3D(0.0, 0.5, 1.0); // Blue
    earth.physical.texturePath = "textures/earth.jpg";
    
    earth.hasRings = false;
    earth.moons = {"Moon"};
    
    planetDataMap["Earth"] = earth;
}

void PlanetaryData::initMars() {
    PlanetData mars;
    mars.name = "Mars";
    mars.description = "The Red Planet, potential future human destination";
    
    // NASA JPL Horizons orbital elements (J2000.0)
    mars.orbital.semiMajorAxis = 1.523679342; // AU
    mars.orbital.eccentricity = 0.09341233;
    mars.orbital.inclination = 1.85061; // degrees
    mars.orbital.longitudeAscendingNode = 49.57854; // degrees
    mars.orbital.argumentPerihelion = 286.50214; // degrees
    mars.orbital.meanAnomaly = 19.41245; // degrees
    mars.orbital.epoch = J2000_EPOCH;
    mars.orbital.dailyMotion = 0.524020; // degrees/day
    mars.orbital.period = 1.8808476; // years
    
    // Physical properties from NASA Mars fact sheet
    // https://nssdc.gsfc.nasa.gov/planetary/factsheet/marsfact.html
    mars.physical.mass = 6.39e23; // kg
    mars.physical.radius = 3396.2; // km (equatorial)
    mars.physical.density = 3.9335; // g/cm³
    mars.physical.rotationPeriod = 24.6229; // hours (sidereal)
    mars.physical.albedo = 0.150; // geometric albedo
    mars.physical.color = Vector3D(0.8, 0.4, 0.2); // Reddish-brown
    mars.physical.texturePath = "textures/mars.jpg";
    
    mars.hasRings = false;
    mars.moons = {"Phobos", "Deimos"};
    
    planetDataMap["Mars"] = mars;
}

void PlanetaryData::initJupiter() {
    PlanetData jupiter;
    jupiter.name = "Jupiter";
    jupiter.description = "Largest planet, gas giant with Great Red Spot";
    
    // NASA JPL Horizons orbital elements (J2000.0)
    jupiter.orbital.semiMajorAxis = 5.20336301; // AU
    jupiter.orbital.eccentricity = 0.04839266;
    jupiter.orbital.inclination = 1.30530; // degrees
    jupiter.orbital.longitudeAscendingNode = 100.55615; // degrees
    jupiter.orbital.argumentPerihelion = 275.06648; // degrees
    jupiter.orbital.meanAnomaly = 20.02051; // degrees
    jupiter.orbital.epoch = J2000_EPOCH;
    jupiter.orbital.dailyMotion = 0.083091; // degrees/day
    jupiter.orbital.period = 11.862615; // years
    
    // Physical properties from NASA Jupiter fact sheet
    // https://nssdc.gsfc.nasa.gov/planetary/factsheet/jupiterfact.html
    jupiter.physical.mass = 1.89813e27; // kg
    jupiter.physical.radius = 71492.0; // km (equatorial)
    jupiter.physical.density = 1.326; // g/cm³
    jupiter.physical.rotationPeriod = 9.9250; // hours (System I)
    jupiter.physical.albedo = 0.52; // geometric albedo
    jupiter.physical.color = Vector3D(0.9, 0.7, 0.5); // Cream with bands
    jupiter.physical.texturePath = "textures/jupiter.jpg";
    
    jupiter.hasRings = true; // Jupiter has a faint ring system
    jupiter.moons = {"Io", "Europa", "Ganymede", "Callisto", "Amalthea", "Himalia"};
    
    planetDataMap["Jupiter"] = jupiter;
}

void PlanetaryData::initSaturn() {
    PlanetData saturn;
    saturn.name = "Saturn";
    saturn.description = "Gas giant with spectacular ring system";
    
    // NASA JPL Horizons orbital elements (J2000.0)
    saturn.orbital.semiMajorAxis = 9.58260997; // AU
    saturn.orbital.eccentricity = 0.05415060;
    saturn.orbital.inclination = 2.48446; // degrees
    saturn.orbital.longitudeAscendingNode = 113.71504; // degrees
    saturn.orbital.argumentPerihelion = 339.39391; // degrees
    saturn.orbital.meanAnomaly = 317.02070; // degrees
    saturn.orbital.epoch = J2000_EPOCH;
    saturn.orbital.dailyMotion = 0.033460; // degrees/day
    saturn.orbital.period = 29.447498; // years
    
    // Physical properties from NASA Saturn fact sheet
    // https://nssdc.gsfc.nasa.gov/planetary/factsheet/saturnfact.html
    saturn.physical.mass = 5.68319e26; // kg
    saturn.physical.radius = 60268.0; // km (equatorial)
    saturn.physical.density = 0.687; // g/cm³ (less dense than water!)
    saturn.physical.rotationPeriod = 10.6562; // hours (System I)
    saturn.physical.albedo = 0.47; // geometric albedo
    saturn.physical.color = Vector3D(0.8, 0.7, 0.4); // Pale gold
    saturn.physical.texturePath = "textures/saturn.jpg";
    
    saturn.hasRings = true; // Saturn has the most prominent ring system
    saturn.moons = {"Mimas", "Enceladus", "Tethys", "Dione", "Rhea", "Titan", "Iapetus"};
    
    planetDataMap["Saturn"] = saturn;
}

void PlanetaryData::initUranus() {
    PlanetData uranus;
    uranus.name = "Uranus";
    uranus.description = "Ice giant, rotates on its side";
    
    // NASA JPL Horizons orbital elements (J2000.0)
    uranus.orbital.semiMajorAxis = 19.21844606; // AU
    uranus.orbital.eccentricity = 0.04716706;
    uranus.orbital.inclination = 0.76986; // degrees
    uranus.orbital.longitudeAscendingNode = 74.22988; // degrees
    uranus.orbital.argumentPerihelion = 96.99885; // degrees
    uranus.orbital.meanAnomaly = 142.95570; // degrees
    uranus.orbital.epoch = J2000_EPOCH;
    uranus.orbital.dailyMotion = 0.011720; // degrees/day
    uranus.orbital.period = 84.016846; // years
    
    // Physical properties from NASA Uranus fact sheet
    // https://nssdc.gsfc.nasa.gov/planetary/factsheet/uranusfact.html
    uranus.physical.mass = 8.68103e25; // kg
    uranus.physical.radius = 25559.0; // km (equatorial)
    uranus.physical.density = 1.270; // g/cm³
    uranus.physical.rotationPeriod = -17.24; // hours (retrograde, ~17h 14m)
    uranus.physical.albedo = 0.51; // geometric albedo
    uranus.physical.color = Vector3D(0.7, 0.8, 0.9); // Pale blue-green
    uranus.physical.texturePath = "textures/uranus.jpg";
    
    uranus.hasRings = true; // Uranus has faint rings
    uranus.moons = {"Ariel", "Umbriel", "Titania", "Oberon", "Miranda"};
    
    planetDataMap["Uranus"] = uranus;
}

void PlanetaryData::initNeptune() {
    PlanetData neptune;
    neptune.name = "Neptune";
    neptune.description = "Farthest planet, windy ice giant";
    
    // NASA JPL Horizons orbital elements (J2000.0)
    neptune.orbital.semiMajorAxis = 30.11038687; // AU
    neptune.orbital.eccentricity = 0.00858587;
    neptune.orbital.inclination = 1.76917; // degrees
    neptune.orbital.longitudeAscendingNode = 131.72169; // degrees
    neptune.orbital.argumentPerihelion = 272.84609; // degrees
    neptune.orbital.meanAnomaly = 256.22800; // degrees
    neptune.orbital.epoch = J2000_EPOCH;
    neptune.orbital.dailyMotion = 0.005981; // degrees/day
    neptune.orbital.period = 164.79132; // years
    
    // Physical properties from NASA Neptune fact sheet
    // https://nssdc.gsfc.nasa.gov/planetary/factsheet/neptunefact.html
    neptune.physical.mass = 1.02410e26; // kg
    neptune.physical.radius = 24764.0; // km (equatorial)
    neptune.physical.density = 1.638; // g/cm³
    neptune.physical.rotationPeriod = 16.11; // hours (sidereal)
    neptune.physical.albedo = 0.41; // geometric albedo
    neptune.physical.color = Vector3D(0.2, 0.4, 0.8); // Deep blue
    neptune.physical.texturePath = "textures/neptune.jpg";
    
    neptune.hasRings = true; // Neptune has faint rings
    neptune.moons = {"Triton", "Proteus", "Nereid", "Larissa", "Galatea"};
    
    planetDataMap["Neptune"] = neptune;
}

const PlanetData& PlanetaryData::getPlanetData(const std::string& name) {
    if (!initialized) initialize();
    return planetDataMap.at(name);
}

const std::vector<std::string>& PlanetaryData::getPlanetNames() {
    if (!initialized) initialize();
    return planetNames;
}

const std::map<std::string, PlanetData>& PlanetaryData::getAllPlanetData() {
    if (!initialized) initialize();
    return planetDataMap;
}

// Convert degrees to radians
inline double degToRad(double degrees) {
    return degrees * M_PI / 180.0;
}

// Calculate initial position and velocity from orbital elements
// Using standard orbital mechanics formulas
void PlanetaryData::calculateInitialState(
    const OrbitalElements& elements,
    double& x, double& y, double& z,
    double& vx, double& vy, double& vz
) {
    // Convert angles to radians
    double i = degToRad(elements.inclination);
    double omega = degToRad(elements.longitudeAscendingNode);
    double w = degToRad(elements.argumentPerihelion);
    double M = degToRad(elements.meanAnomaly);
    
    // Calculate eccentric anomaly E from mean anomaly M
    // Using iterative method for Kepler's equation: M = E - e*sin(E)
    double e = elements.eccentricity;
    double E = M;
    for (int iter = 0; iter < 10; ++iter) {
        double delta = (M - (E - e * sin(E))) / (1 - e * cos(E));
        E += delta;
        if (fabs(delta) < 1e-12) break;
    }
    
    // Calculate true anomaly nu
    double nu = 2 * atan2(sqrt(1 + e) * sin(E/2), sqrt(1 - e) * cos(E/2));
    
    // Calculate radius r
    double a = elements.semiMajorAxis * AU; // Convert AU to meters
    double r = a * (1 - e * cos(E));
    
    // Calculate position in orbital plane
    double px = r * cos(nu);
    double py = r * sin(nu);
    
    // Rotate to 3D space using orbital elements
    // Rotation matrices: Rz(-omega) * Rx(-i) * Rz(-w)
    double cos_omega = cos(omega);
    double sin_omega = sin(omega);
    double cos_i = cos(i);
    double sin_i = sin(i);
    double cos_w = cos(w);
    double sin_w = sin(w);
    
    // Combined rotation
    x = (cos_omega * cos_w - sin_omega * cos_i * sin_w) * px + 
        (-cos_omega * sin_w - sin_omega * cos_i * cos_w) * py;
    y = (sin_omega * cos_w + cos_omega * cos_i * sin_w) * px + 
        (-sin_omega * sin_w + cos_omega * cos_i * cos_w) * py;
    z = (sin_i * sin_w) * px + (sin_i * cos_w) * py;
    
    // Calculate velocity using vis-viva equation and angular momentum
    // Vis-viva: v = sqrt(GM * (2/r - 1/a))
    double GM = G * SOLAR_MASS;
    double v = sqrt(GM * (2.0/r - 1.0/a));
    
    // Specific angular momentum h = sqrt(GM * a * (1 - e^2))
    double h = sqrt(GM * a * (1 - e * e));
    
    // Velocity in orbital plane
    double vx_orbital = (px * h) / (r * r);
    double vy_orbital = (py * h) / (r * r) - (GM * sin(E)) / h;
    
    // Rotate velocity vector same as position
    vx = (cos_omega * cos_w - sin_omega * cos_i * sin_w) * vx_orbital + 
         (-cos_omega * sin_w - sin_omega * cos_i * cos_w) * vy_orbital;
    vy = (sin_omega * cos_w + cos_omega * cos_i * sin_w) * vx_orbital + 
         (-sin_omega * sin_w + cos_omega * cos_i * cos_w) * vy_orbital;
    vz = (sin_i * sin_w) * vx_orbital + (sin_i * cos_w) * vy_orbital;
}
