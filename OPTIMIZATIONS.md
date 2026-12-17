# Optimisations and numerical choices

This document records the performance and accuracy trade-offs in
the simulator as they actually are. Figures quoted here are
measured or derived, not aspirational; if you change the code,
update this file in the same commit.

## Where the time goes

With 71 bodies (Sun, eight planets, 62 moons) the force loop
evaluates 2,485 pairs. At the default 5-minute maximum step, one
simulated year is 105,192 steps and about 2.6×10⁸ pair evaluations
— a few seconds of CPU. The GUI additionally caps each tick at 2
simulated days (576 steps), so the frame rate, not the requested
speed, is the limit at high time scales. The simulation core is
never the bottleneck at this scale; rendering and Qt event
handling dominate, and both are comfortably within a 16 ms frame
budget on modest hardware (including Mesa lavapipe software
Vulkan, which CI uses).

## What is implemented

- **One force evaluation per leapfrog step.** Accelerations are
  cached between steps (kick-drift-kick reuses the final
  acceleration of the previous step as the initial acceleration of
  the next), halving the force work versus a naive implementation.
- **Each pair evaluated once.** Newton's third law applies the
  interaction to both bodies with their respective masses, halving
  the square roots and divisions again.
- **Bounded internal step.** `advance()` subdivides to at most
  5-minute steps regardless of GUI speed, so accuracy does not
  degrade when the user selects 365 days/second; the cost is
  linear in simulated time, which is the honest price.
- **Statistics throttling.** Energy/momentum diagnostics are O(N²)
  and refresh at 4 Hz in the GUI, not per frame.
- **No per-frame allocation in the renderer hot path** beyond the
  scene vectors the GUI rebuilds each tick (71 bodies, capped
  trails). Trail vertices are written into a persistent
  host-visible buffer that only grows when capacity is exceeded.
- **Geometry uploaded once** to device-local memory via staging
  buffers; per-frame GPU work is one uniform-buffer write, push
  constants per body, and a handful of draw calls.

## Accuracy choices

- Double precision everywhere in physics. Positions ~10¹¹ m and
  velocities ~10⁴ m/s cannot be represented usefully in float.
- Plummer softening ε = 10⁴ m (10 km) regularises exact overlaps;
  its effect at 1 AU is ~(ε/r)² ≈ 4×10⁻¹⁵ relative and does not
  measurably alter orbits (the closest regular orbit, Phobos at
  9,376 km from Mars' centre, sees ~10⁻⁶). The energy diagnostic
  uses the matching softened potential.
- Leapfrog is symplectic: energy error oscillates in a bounded
  band instead of drifting. Measured relative energy drift over
  one Julian year from J2000 is about 1.4×10⁻¹² at the default
  5-minute step with all 71 bodies.
- Smaller steps buy accuracy linearly in cost. Halving the maximum
  step (5 minutes to 2.5 minutes) reduces the leapfrog phase error
  roughly fourfold (second-order method) and is available via
  `NBodySimulator::setMaxStepSeconds`.

## Deliberately not implemented

- **Barnes–Hut / octree, SIMD force loops, GPU compute.** All are
  pointless for 2,485 pairs and would add approximation error or
  complexity for no measurable gain. They become relevant only if
  thousands of asteroids are added; the honest first step then is
  a structure-of-arrays body layout plus OpenMP over bodies, and
  only after that an approximate tree method with its error stated.
- **Higher-order integrators (e.g. Yoshida 4th order, Wisdom–
  Holman).** Leapfrog at the default 5-minute steps already keeps
  energy drift near 10⁻¹²/year. A Wisdom–Holman Keplerian
  splitting would be the principled upgrade for long-term
  outer-planet accuracy, at significant implementation and testing
  cost.
- **Multithreading.** The workload is too small; thread overhead
  would exceed the force computation.

## Scaling limits

The body cap is 1,000 (`NBodySimulator::MAX_BODIES`, enforced).
At 1,000 bodies a step is ~500,000 pair evaluations, still fine;
the cap exists to bound accidental runaway work, not because the
algorithm breaks there. Trail storage is capped at 480 points per
body, sampled on an orbit-scaled interval (0.005–4.0 days: fast
moons get sub-day points, outer planets every few days), so memory
is bounded regardless of run length.
