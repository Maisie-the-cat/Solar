// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "nbody.h"

#include "../data/moon_data.h"
#include "../data/planetary_data.h"
#include "../utils/constants.h"

#include <cmath>
#include <stdexcept>
#include <utility>

void NBodySimulator::initializeSolarSystem(double epochJulianDate,
                                           bool includeMoons) {
    if (!std::isfinite(epochJulianDate)) {
        throw std::invalid_argument("initializeSolarSystem: bad epoch");
    }
    clear();
    epochJd_ = epochJulianDate;

    for (const PlanetData& data : PlanetaryData::all()) {
        Planet body;
        body.name = data.name;
        body.mass = data.massKg;
        body.radiusKm = data.meanRadiusKm;
        body.color = data.color;
        body.hasRings = data.hasRings;
        body.emissive = (data.name == "Sun");
        if (data.name != "Sun") {
            const StateVector state =
                PlanetaryData::stateAt(data, epochJulianDate);
            body.position = state.position;
            body.velocity = state.velocity;
            body.orbitalPeriodDays =
                std::isfinite(data.orbital.meanLongitudeRate) &&
                        data.orbital.meanLongitudeRate > 0.0
                    ? 360.0 / (data.orbital.meanLongitudeRate / 36525.0)
                    : 0.0;
            body.semiMajorAxisKm =
                data.orbital.semiMajorAxisAu * Constants::AU / 1000.0;
        }
        addBody(std::move(body));
    }

    if (includeMoons) {
        // Moons are full N-body bodies. Each moon starts from its
        // parent-relative mean elements; parent and moons are then
        // distributed about the planet-system barycentre state
        // above, so total momentum bookkeeping stays exact.
        for (const MoonData& moon : MoonDataSet::all()) {
            const Planet* parentPtr = find(moon.parent);
            if (parentPtr == nullptr) continue;  // e.g. Charon/Pluto
            const Planet parent = *parentPtr;
            const StateVector rel = MoonDataSet::relativeStateAt(
                moon, parent.mass, epochJulianDate);
            Planet body;
            body.name = moon.name;
            body.parentName = moon.parent;
            body.isMoon = true;
            body.mass = moon.massKg;
            body.radiusKm = moon.radiusKm;
            auto linear = [](unsigned channel) {
                return std::pow(static_cast<double>(channel) / 255.0, 2.2);
            };
            body.color = {linear((moon.colourRgb >> 16) & 0xff),
                          linear((moon.colourRgb >> 8) & 0xff),
                          linear(moon.colourRgb & 0xff)};
            body.position = parent.position + rel.position;
            body.velocity = parent.velocity + rel.velocity;
            body.orbitalPeriodDays = moon.periodDays;
            body.semiMajorAxisKm = moon.semiMajorAxisKm;
            addBody(std::move(body));
        }
        // Shift each planet system so its barycentre sits on the
        // element state: subtract the mass-weighted mean offset of
        // (parent at 0, moons at their relative states).
        for (Planet& parent : bodies_) {
            if (parent.isMoon || parent.emissive) continue;
            double totalMass = parent.mass;
            Vector3D offsetPos, offsetVel;
            for (const Planet& b : bodies_) {
                if (!b.isMoon || b.parentName != parent.name) continue;
                totalMass += b.mass;
                offsetPos += (b.position - parent.position) * b.mass;
                offsetVel += (b.velocity - parent.velocity) * b.mass;
            }
            if (totalMass <= parent.mass) continue;
            offsetPos *= 1.0 / totalMass;
            offsetVel *= 1.0 / totalMass;
            parent.position -= offsetPos;
            parent.velocity -= offsetVel;
            for (Planet& b : bodies_) {
                if (!b.isMoon || b.parentName != parent.name) continue;
                b.position -= offsetPos;
                b.velocity -= offsetVel;
            }
        }
    }

    // Shift to the barycentric frame: centre of mass at the origin,
    // total momentum zero. Without this the heliocentric initial
    // conditions make the whole system drift at ~12 m/s (mostly
    // Jupiter's reflex motion) and pin the Sun unrealistically.
    double totalMass = 0.0;
    Vector3D comPosition, comVelocity;
    for (const Planet& b : bodies_) {
        totalMass += b.mass;
        comPosition += b.position * b.mass;
        comVelocity += b.velocity * b.mass;
    }
    comPosition *= 1.0 / totalMass;
    comVelocity *= 1.0 / totalMass;
    for (Planet& b : bodies_) {
        b.position -= comPosition;
        b.velocity -= comVelocity;
    }

    elapsed_ = 0.0;
    accelerationsValid_ = false;
    ensureAccelerations();
    initial_ = bodies_;
}

void NBodySimulator::initializeSolarSystemNow() {
    initializeSolarSystem(PlanetaryData::julianDateNow());
}

void NBodySimulator::addBody(Planet body) {
    if (bodies_.size() >= MAX_BODIES) {
        throw std::length_error("NBodySimulator: MAX_BODIES exceeded");
    }
    if (!(body.mass > 0.0) || !body.position.isFinite() ||
        !body.velocity.isFinite()) {
        throw std::invalid_argument("addBody: non-finite state or mass");
    }
    bodies_.push_back(std::move(body));
    accelerationsValid_ = false;
}

void NBodySimulator::clear() {
    bodies_.clear();
    initial_.clear();
    elapsed_ = 0.0;
    accelerationsValid_ = false;
}

void NBodySimulator::computeAccelerations() {
    for (Planet& b : bodies_) b.acceleration = Vector3D::zero();
    const double eps2 = Constants::SOFTENING_EPSILON *
                        Constants::SOFTENING_EPSILON;
    for (std::size_t i = 0; i < bodies_.size(); ++i) {
        for (std::size_t j = i + 1; j < bodies_.size(); ++j) {
            Planet& a = bodies_[i];
            Planet& b = bodies_[j];
            const Vector3D r = b.position - a.position;
            const double r2soft = r.magnitudeSquared() + eps2;
            const double inv = 1.0 / (r2soft * std::sqrt(r2soft));
            // One evaluation, both bodies (Newton's third law):
            // a_a += G m_b r / (r^2+eps^2)^3/2
            // a_b -= G m_a r / (r^2+eps^2)^3/2
            a.acceleration += r * (Constants::G * b.mass * inv);
            b.acceleration -= r * (Constants::G * a.mass * inv);
        }
    }
    accelerationsValid_ = true;
}

void NBodySimulator::ensureAccelerations() {
    if (!accelerationsValid_) computeAccelerations();
}

void NBodySimulator::step(double dt) {
    if (!std::isfinite(dt) || dt == 0.0) {
        throw std::invalid_argument("step: dt must be finite and non-zero");
    }
    ensureAccelerations();
    const double half = 0.5 * dt;
    for (Planet& b : bodies_) b.velocity += b.acceleration * half;  // kick
    for (Planet& b : bodies_) b.position += b.velocity * dt;        // drift
    computeAccelerations();
    for (Planet& b : bodies_) b.velocity += b.acceleration * half;  // kick
    elapsed_ += dt;
}

void NBodySimulator::advance(double simSeconds) {
    if (!std::isfinite(simSeconds)) {
        throw std::invalid_argument("advance: non-finite interval");
    }
    if (simSeconds == 0.0) return;
    const double steps = std::ceil(std::abs(simSeconds) / maxStep_);
    if (steps >= 9.0e18) {
        throw std::invalid_argument(
            "advance: interval needs more steps than can be counted");
    }
    const double dt = simSeconds / steps;
    const auto count = static_cast<long long>(steps);
    for (long long i = 0; i < count; ++i) step(dt);
}

void NBodySimulator::setMaxStepSeconds(double seconds) {
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        throw std::invalid_argument("setMaxStepSeconds: must be positive");
    }
    maxStep_ = seconds;
}

const Planet* NBodySimulator::find(const std::string& name) const {
    for (const Planet& b : bodies_) {
        if (b.name == name) return &b;
    }
    return nullptr;
}

double NBodySimulator::totalEnergy() const {
    double total = 0.0;
    for (const Planet& b : bodies_) total += b.kineticEnergy();
    for (std::size_t i = 0; i < bodies_.size(); ++i) {
        for (std::size_t j = i + 1; j < bodies_.size(); ++j) {
            total += bodies_[i].potentialEnergy(bodies_[j]);
        }
    }
    return total;
}

Vector3D NBodySimulator::totalMomentum() const {
    Vector3D total;
    for (const Planet& b : bodies_) total += b.velocity * b.mass;
    return total;
}

Vector3D NBodySimulator::totalAngularMomentum() const {
    Vector3D total;
    for (const Planet& b : bodies_) {
        total += b.position.cross(b.velocity) * b.mass;
    }
    return total;
}

void NBodySimulator::reset() {
    if (initial_.empty()) return;
    bodies_ = initial_;
    elapsed_ = 0.0;
    accelerationsValid_ = false;
    ensureAccelerations();
}
