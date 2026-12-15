# Solar System Simulator

A Newtonian N-body simulation of the Sun and the eight planets, with
real masses, real orbital initial conditions from NASA JPL Keplerian
elements, a Qt 6 desktop GUI, and a Vulkan renderer that draws the
Sun, lit planets, Saturn's and Uranus's rings, fading orbit trails
and a background starfield.

The physics is the point of this project, so it is worth stating
plainly what is real and what is not:

- **Positions, distances, velocities, masses and gravity are real.**
  Bodies attract each other with Newton's law using the CODATA 2018
  gravitational constant, start from JPL orbital elements propagated
  to the date you choose, and are integrated in a barycentric frame
  (the Sun wobbles around the centre of mass, as it really does).
- **Body sizes in the renderer are exaggerated.** At true scale
  Earth (radius 4.3×10⁻⁵ AU) would be far below one pixel at system
  scale. Planet display radii use the documented visual scale in
  [Renderer](#renderer); positions remain true to scale.
- **This is not an ephemeris.** Initial conditions come from JPL's
  approximate Keplerian elements, whose nominal errors reach
  ~1.5 million km for Saturn. Do not use this program for
  navigation, telescope pointing, or anything safety-related.

Licence: **GPL-3.0-or-later** (see [LICENSE](LICENSE)).

## Contents

- [Features](#features)
- [Physics model](#physics-model)
- [Initial conditions and accuracy](#initial-conditions-and-accuracy)
- [Building](#building)
- [Running](#running)
- [Controls](#controls)
- [Renderer](#renderer)
- [Architecture](#architecture)
- [Testing](#testing)
- [Limitations](#limitations)
- [Development](#development)

## Features

- Sun + Mercury…Neptune as mutually gravitating bodies (every body
  attracts every other body; nothing is pinned).
- Initial state for any date from JPL Keplerian elements and rates,
  propagated from J2000; defaults to the current date.
- Kick-drift-kick leapfrog integration with cached accelerations,
  6-hour maximum internal step, forward and reverse time.
- Barycentric frame: zero total momentum, centre of mass at origin.
- Qt 6 GUI: play/pause, reset to epoch, logarithmic speed control
  (0.01 to 365 simulated days per second), live date, energy and
  momentum diagnostics, per-body distance/speed/mass/radius.
- Camera modes: orbit, follow a body, top-down; drag to rotate,
  mouse wheel to zoom.
- Vulkan renderer: swapchain with resize handling, depth buffer,
  lit spheres with a correct day/night terminator, emissive Sun
  with limb darkening, alpha-blended banded rings for Saturn and
  Uranus (with their real axial tilts), orbit trails that fade with
  age, deterministic starfield, optional validation layers, and a
  frame-capture mode used for automated visual verification.
- Headless console mode with no dependencies beyond a C++20
  compiler and CMake, for servers, CI and scripting.
- Known-answer physics test suite (see [Testing](#testing)) run in
  CI in three configurations: headless, ASan/UBSan, and full
  Qt+Vulkan with a software-Vulkan render smoke test.

Not implemented, and not claimed: moons as simulated bodies (Earth
uses Earth/Moon barycentre elements with the combined mass),
textures, relativity, tides, collisions, asteroids/comets, and
planetary rotation/axial tilt for the globes themselves (ring tilt
only). See [Limitations](#limitations).

## Physics model

### Gravity

Each pair of bodies interacts through Newton's law of gravitation
with Plummer softening:

```
a_i = Σ_j  G · m_j · r_ij / (|r_ij|² + ε²)^(3/2)
```

where `r_ij` is the vector from body *i* to body *j*,
`G = 6.67430×10⁻¹¹ m³ kg⁻¹ s⁻²` (CODATA 2018), and the softening
length `ε = 10⁶ m` (1,000 km). Softening only regularises the force
at separations far below any planetary distance: at 1 AU it changes
the acceleration by a relative factor of order (ε/r)² ≈ 4×10⁻¹⁷.
The energy diagnostic uses the matching softened potential,
`U = −G·m₁·m₂ / sqrt(|r|² + ε²)`, so force and energy are
consistent.

Sanity anchor: Earth's acceleration toward the Sun at 1 AU is
`GM☉/AU² = 0.005930 m/s²`, and the test suite checks exactly that.

### Integrator

Kick-drift-kick leapfrog: half-step velocity update, full-step
position drift, recompute accelerations, half-step velocity update.
It is second-order, symplectic (energy error stays bounded instead
of drifting secularly) and time-reversible, which the tests verify
by running 90 days forward and back and recovering Mars's position
to well under a kilometre.

Accelerations are cached between steps, so each step costs exactly
one force evaluation, and each pair interaction is evaluated once
and applied to both bodies via Newton's third law.

`advance()` subdivides any requested interval into steps of at most
6 hours. Mercury — the fastest planet, 88-day period,
eccentricity 0.206 — then gets roughly 350 steps per orbit. Over
one Julian year from J2000 the measured relative total-energy drift
is about 4×10⁻¹¹, and Earth returns to within 0.0034 AU of its
starting point (the residual is mostly that a Julian year is not
exactly Earth's orbital period).

### Units and frame

SI units throughout the physics core: metres, kilograms, seconds,
double precision. Coordinates are barycentric, referred to the mean
ecliptic and equinox of J2000 (x toward the vernal equinox, z
toward ecliptic north). The renderer maps these to a right-handed
scene frame in AU with +Y up:
`scene = (ecliptic.x, ecliptic.z, −ecliptic.y)`, so viewed from
ecliptic north the planets orbit counter-clockwise, as in reality.

## Initial conditions and accuracy

Orbital elements are the JPL Keplerian elements and rates of
Standish & Williams (1992), Table 1, published by NASA JPL at
<https://ssd.jpl.nasa.gov/planets/approx_pos.html>: semi-major axis,
eccentricity, inclination, mean longitude, longitude of perihelion
and longitude of ascending node at J2000, each with a linear rate
per Julian century, valid 1800–2050 AD. For a requested date the
elements are propagated with their rates, Kepler's equation
`M = E − e·sin E` is solved by Newton iteration, and the velocity
is the exact two-body velocity in the perifocal frame,

```
vx = −(μ/h)·sin ν,   vy = (μ/h)·(e + cos ν),
μ = G·(M☉ + m),      h = sqrt(μ·a·(1 − e²)),
```

which at perihelion is purely tangential, as it must be. The
resulting heliocentric states are then shifted into the barycentric
frame. Masses and mean radii are NASA planetary fact sheet values
(<https://nssdc.gsfc.nasa.gov/planetary/factsheet/>); Earth uses the
Earth/Moon barycentre elements with the combined Earth+Moon mass
(6.0457×10²⁴ kg), because that is how JPL publishes them.

JPL's nominal errors for this approximation over 1800–2050 reach
about 1,000 km (Mercury) to 1.5 million km (Saturn) in heliocentric
distance and up to 600 arcseconds in Saturn's longitude. After the
initial epoch, accuracy is further limited by the Newtonian model
itself: no relativity (Mercury's perihelion precession will be
wrong by the famous 43 arcseconds per century), no lunar
perturbation on Earth, no major asteroids, no solar oblateness or
radiation pressure. Within those limits the dynamics are honest:
orbits have the right periods (Mercury 87.969 days, Earth
365.256 days, Neptune 164.8 years — all checked by tests), the
right speeds (Earth 29.78 km/s mean, 30.29 km/s near perihelion in
early January), and conserved energy, momentum and angular
momentum.

## Building

Requirements: CMake ≥ 3.16 and a C++20 compiler. The GUI
additionally needs Qt 6 Widgets; the renderer needs Vulkan headers
and a Vulkan driver at runtime. Requested features are never
silently dropped: asking for the GUI or Vulkan without the
dependency fails configuration with an explanation.

### Headless (console + tests, no dependencies)

```bash
cmake -S . -B build -DWITH_QT_GUI=OFF -DWITH_VULKAN=OFF
cmake --build build --parallel
./build/bin/physics_tests
./build/bin/SolarSystemSimulator --console --days 365.25
```

### Full GUI with Vulkan renderer

Debian/Ubuntu packages:

```bash
sudo apt install qt6-base-dev libvulkan-dev mesa-vulkan-drivers
cmake -S . -B build -DWITH_QT_GUI=ON -DWITH_VULKAN=ON
cmake --build build --parallel
./build/bin/SolarSystemSimulator
```

Arch packages: `qt6-base vulkan-headers vulkan-icd-loader` plus a
driver (`vulkan-radeon`, `vulkan-intel`, or `vulkan-swrast` for
software rendering). Fedora: `qt6-qtbase-devel vulkan-loader-devel`
plus a Mesa Vulkan driver.

A Qt-only build (`-DWITH_QT_GUI=ON -DWITH_VULKAN=OFF`) also works:
the window explains that the renderer is unavailable instead of
showing a fake black rectangle, and the simulation controls and
statistics still run. `-DWITH_VULKAN=ON` without Qt is rejected at
configure time, because Qt provides the window and Vulkan surface.

Other options: `-DBUILD_TESTS=OFF`, and
`-DENABLE_SANITIZERS=ON` for AddressSanitizer + UBSan builds.
Warnings are enabled (`-Wall -Wextra -Wpedantic`, `/W4` on MSVC)
and the tree builds warning-free.

## Running

```
SolarSystemSimulator [options]

  --console            run the text simulation (no GUI)
  --days N             console: simulated days (default 365.25)
  --epoch-jd JD        start epoch as Julian Date (default: now)
  --epoch YYYY-MM-DD   start epoch as a UTC date
  --speed D            GUI: simulated days per second (default 1)
  --paused             GUI: start paused
  --distance AU        GUI: initial camera distance in AU
  --follow NAME        GUI: follow a body (e.g. Saturn)
  --validation         GUI: enable Vulkan validation layers if available
  --capture FILE.ppm   GUI: render, save a PPM frame, quit
  --capture-frames N   frames to render before capture (default 30)
  --help               usage text
```

Examples:

```bash
# One year from J2000 in the console, with energy-drift report
./build/bin/SolarSystemSimulator --console --epoch 2000-01-01 --days 365.25

# GUI starting today, following Saturn
./build/bin/SolarSystemSimulator --follow Saturn

# Headless render check (software Vulkan works: Mesa lavapipe)
xvfb-run ./build/bin/SolarSystemSimulator --epoch 2026-12-15 \
    --speed 20 --distance 6 --capture frame.ppm --capture-frames 300
```

The console prints initial and final state tables (position in AU,
heliocentric distance, orbital speed), total energy and momentum,
and the relative energy drift over the run.

## Controls

| Input | Action |
|---|---|
| Drag (left mouse) | Orbit camera around its target |
| Mouse wheel | Zoom in/out |
| Space | Play / pause |
| R | Reset to the epoch state |
| Speed slider | 0.01–365 simulated days per second (logarithmic) |
| Camera mode | Orbit / Follow body / Top-down |
| Body selector | Body for follow mode and the info panel |

Top-down mode looks along ecliptic north with ecliptic +x to the
right, so orbits run counter-clockwise on screen. Follow mode
tracks the selected body while still allowing drag-orbit and zoom;
switching to it frames the body at twelve visual radii.

## Renderer

The renderer (`src/rendering/vulkan_renderer.*`) is a complete
Vulkan implementation, not a placeholder:

- Physical-device selection by capability (graphics + present
  queues, swapchain extension, surface formats/modes) scored
  discrete > integrated > virtual > CPU, so software lavapipe works
  for CI while real GPUs are preferred when present.
- Logical device, swapchain (sRGB format preferred, mailbox present
  mode if available, FIFO otherwise), depth buffer
  (D32/D24, whichever the device supports), render pass,
  framebuffers, and swapchain recreation on resize or
  out-of-date/suboptimal presentation.
- Three pipelines sharing one descriptor set (camera/light uniform
  buffer): lit spheres (Lambert diffuse from the Sun's actual
  position plus a small ambient term; emissive Sun with limb
  darkening), alpha-blended banded rings, and line-strip orbit
  trails plus a point-sprite starfield.
- Push constants carry each body's model matrix, colour and shading
  flags; geometry is a 48×32-segment sphere and a 128-segment ring
  annulus (inner 1.4, outer 2.3 visual radii), uploaded once to
  device-local memory through staging buffers.
- Two frames in flight with per-frame fences/semaphores and
  per-swapchain-image render-finished semaphores; every `VkResult`
  is checked and failures throw with the failing call named.
- Shaders are GLSL in `shaders/`, compiled to SPIR-V and embedded
  in `src/rendering/shaders_spv.h`, so the program needs no shader
  files at runtime and CI needs no shader compiler.
- Frame capture (`--capture`) copies the swapchain image to a PPM
  when the surface supports `TRANSFER_SRC`, which is how the
  renderer is visually verified in CI and during development.
- Validation layers are opt-in (`--validation`) and only requested
  if actually installed; requesting a missing layer would make
  instance creation fail on machines without the Vulkan SDK.

Visual scale, stated plainly: positions and distances are true AU
scale. Display radii are `0.30 AU` for the Sun and
`0.045 AU · sqrt(R/R⊕)` capped at `0.15 AU` for planets (Mercury
≈0.028 AU, Earth 0.045 AU, Jupiter 0.15 AU). Rings use the real
axial tilts of Saturn (26.7°) and Uranus (97.8°) but stylised
banding. Colours are representative, not textured. The starfield is
a deterministic 2,500-point shell at 120 AU, purely decorative.

## Architecture

```
src/
  main.cpp                  CLI, console simulation, GUI entry
  data/planetary_data.*     JPL elements/rates, masses, radii,
                            Kepler solver, element -> state vector,
                            Julian-date conversions
  physics/planet.*          one body; gravity + energy of a pair
  physics/nbody.*           leapfrog integrator, barycentric
                            initialisation, diagnostics
  rendering/camera.*        orbit/follow/top-down camera, scene
                            frame mapping, visual size scale
  rendering/scene.h         Vulkan-free scene description
  rendering/vulkan_renderer.*  the Vulkan renderer
  rendering/shaders_spv.h   embedded SPIR-V (generated)
  gui/main_window.*         window, time model, trails, input
  gui/control_panel.*       playback/speed/camera/stats panel
  gui/vulkan_window.*       QWindow + QVulkanInstance host
  utils/                    constants, Vector3D, Matrix4x4
shaders/                    GLSL sources for the embedded SPIR-V
tests/physics_tests.cpp     known-answer physics tests
```

The physics core (`solar_core` CMake target: data, physics, camera,
maths) has no Qt or Vulkan dependency, which is what makes the
headless build and the test suite dependency-free. The GUI time
model advances the simulator by real elapsed time × speed, capped
at 30 simulated days per tick so a stalled frame cannot cause a
catch-up burst; statistics refresh at 4 Hz because they are O(N²)
diagnostics, while rendering runs at display rate.

## Testing

`tests/physics_tests.cpp` is a dependency-free known-answer suite;
it exits non-zero on any failure. It checks, among other things:

- Earth's solar gravity at 1 AU equals 0.005930 m/s² and points at
  the Sun.
- Circular-orbit speed at 1 AU is 29.78 km/s, velocity is
  tangential, and the Kepler period is 365.256 days; a simulated
  Earth returns to its start after one period.
- Earth's J2000 state: 0.983 AU from the Sun at 30.29 km/s (near
  perihelion, early January).
- Kepler's equation residuals below 10⁻¹², including Mercury's
  eccentricity.
- Barycentric momentum ~0; total energy relative drift < 10⁻⁷ and
  angular momentum conserved over a simulated year; Mercury stays
  in its orbit; Mercury/Neptune periods from element rates.
- Leapfrog time-reversibility over 90 days.
- Input validation: NaN advance, zero step, negative max step and
  exceeding the 1,000-body cap are all rejected.
- Calendar ↔ Julian-date round trip, and Vulkan clip-space
  projection conventions (centre, up, right, depth range).

CI (`.github/workflows/ci.yml`) runs three jobs on every push and
pull request: headless build + tests + one-year console smoke test;
ASan/UBSan build + tests; and Qt+Vulkan build + tests + a real
rendered-frame capture under Xvfb with Mesa lavapipe software
Vulkan. The renderer has additionally been visually verified
during development by capturing frames (system view, trails,
Saturn follow view) and inspecting them; it has not yet been run
on a physical discrete GPU by the maintainer, so driver-specific
behaviour there is unverified — reports welcome.

## Limitations

- Newtonian gravity only: no general relativity, so Mercury's
  perihelion precession is missing its relativistic 43″/century.
- No moons as bodies, no asteroids/comets, no collisions, no
  tides, no radiation pressure, no planetary rotation or globe
  axial tilt, no textures.
- Initial conditions are JPL approximate elements (see accuracy
  notes above); the integrator faithfully evolves those initial
  conditions, it cannot make them more accurate than they are.
- Dates use UTC in place of TT/TDB; the ~69-second offset is far
  below the elements' accuracy and is ignored deliberately.
- The force loop is O(N²) with a 1,000-body cap. That is the right
  trade-off for nine bodies (36 pairs); Barnes–Hut or GPU compute
  would only matter with thousands of asteroids, at which point a
  structure-of-arrays layout and OpenMP over bodies is the honest
  first step (see [OPTIMIZATIONS.md](OPTIMIZATIONS.md)).

## Development

Regenerating the embedded SPIR-V after editing shaders:

```bash
for s in shaders/*.vert shaders/*.frag; do
  glslangValidator -V "$s" -o "$s.spv"
done
python3 - <<'EOF'
import pathlib, struct
out = ["#pragma once",
"// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.",
"//",
"// SPIR-V bytecode compiled from the GLSL sources in shaders/.",
"// Embedded so the program needs no shader files at runtime and",
"// CI needs no shader compiler. Regenerate after editing shaders:",
"//   for s in shaders/*.vert shaders/*.frag; do",
"//     glslangValidator -V $s -o $s.spv; done",
"// then re-run the generator snippet in README.md (Development).",
"",
"#include <cstddef>",
"#include <cstdint>",
"",
"namespace shaders {"]
for name in ["body_vert", "body_frag", "trail_vert", "trail_frag"]:
    data = pathlib.Path(f"shaders/{name.replace('_', '.', 1)}.spv").read_bytes()
    words = struct.unpack("<%dI" % (len(data) // 4), data)
    out.append(f"inline constexpr std::uint32_t {name}[] = {{")
    for i in range(0, len(words), 8):
        out.append("    " + ", ".join(f"0x{w:08x}u" for w in words[i:i+8]) + ",")
    out.append("};")
    out.append(f"inline constexpr std::size_t {name}_size = sizeof({name});")
    out.append("")
out.append("}  // namespace shaders")
pathlib.Path("src/rendering/shaders_spv.h").write_text("\n".join(out) + "\n")
EOF
rm shaders/*.spv
```

Contributions should keep the honesty rules this project now
follows: no feature is documented unless it is implemented and
tested, accuracy claims must state their limits, and physics
changes need a known-answer test.
