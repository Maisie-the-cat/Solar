// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "nbody.h"

#include "../data/planetary_data.h"
#include "../utils/constants.h"

#include <cmath>
#include <stdexcept>
#include <utility>

void NBodySimulator::initializeSolarSystem(double epochJulianDate) {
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
        }
        addBody(std::move(body));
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
