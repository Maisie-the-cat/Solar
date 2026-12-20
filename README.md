# Solar System Simulator

A Newtonian N-body simulation of the Sun, the eight planets and
62 moons, with real masses, real orbital initial conditions from
NASA JPL Keplerian/mean elements, a Qt 6 desktop GUI with
zoom/screenshot/video menus, and a Vulkan renderer (MSAA
anti-aliasing, optional ray-traced shadows) that draws the Sun,
lit planets and moons, Saturn's and Uranus's rings, fading orbit
trails and a background starfield. An Apple Metal backend is
included but **unverified** (see [Renderer](#renderer)).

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
- [Moons](#moons)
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

- Sun + Mercury…Neptune + 62 moons (71 bodies) as mutually
  gravitating bodies (every body attracts every other body;
  nothing is pinned). `--planets-only` omits the moons.
- Initial state for any date from JPL Keplerian elements and rates,
  propagated from J2000; defaults to the current date.
- Kick-drift-kick leapfrog integration with cached accelerations,
  5-minute maximum internal step (fast moons such as Metis and
  Naiad, period ~0.29 days, get ~85 steps per orbit), forward and
  reverse time.
- Barycentric frame: zero total momentum, centre of mass at origin.
- Qt 6 GUI: play/pause, reset to epoch, logarithmic speed control
  (0.01 to 365 simulated days per second), live date, energy and
  momentum diagnostics, per-body distance/speed/mass/radius.
- Camera modes: orbit, follow a body (planets or moons; follow
  framing includes the regular moon system and starts from the
  sunward side), top-down; drag to rotate, mouse wheel or
  View-menu zoom in/out/reset (Ctrl++/Ctrl+-/Ctrl+0).
- Menus: File (screenshot PNG/PPM, video recording to MP4 via
  ffmpeg with PNG-frame fallback, quit), View (zoom, simulation
  speed up/down, show moons, show trails), Render (MSAA
  anti-aliasing Off/2x/4x/8x, ray-traced shadows toggle, disabled
  with an explanation when the GPU lacks VK_KHR_ray_query), Help
  (About, Gamepad / Steam Deck Controls).
- Native gamepad controls for the Steam Deck's built-in controls
  and generic Linux gamepads, read directly from the kernel evdev
  interface (`/dev/input/event*`) — no Steam Input profile, SDL or
  extra dependency, so it works in SteamOS Desktop Mode and on any
  Linux desktop. Sticks orbit/pan, analog triggers zoom, face
  buttons follow/back/toggle, bumpers cycle bodies, D-pad drives
  the menus, with hotplug and a status-bar indicator. **Real Steam
  Deck hardware is unverified** (developed against synthetic evdev
  streams; see [Steam Deck / gamepad
  controls](#steam-deck--gamepad-controls)).
- Vulkan renderer: swapchain with resize handling, depth buffer,
  lit spheres with a correct day/night terminator, emissive Sun
  with limb darkening, alpha-blended banded rings for Saturn and
  Uranus (with their real axial tilts), orbit trails that fade with
  age, deterministic starfield, optional validation layers, and a
  frame-capture mode used for automated visual verification,
  MSAA anti-aliasing with resolve, and optional ray-traced
  shadows (VK_KHR_ray_query shadow rays to the Sun: eclipses and
  moon shadows) with automatic raster fallback.
- Headless console mode with no dependencies beyond a C++20
  compiler and CMake, for servers, CI and scripting.
- Known-answer physics test suite (see [Testing](#testing)) run in
  CI in three configurations: headless, ASan/UBSan, and full
  Qt+Vulkan with a software-Vulkan render smoke test.

Not implemented, and not claimed: textures, relativity, tides,
collisions, asteroids/comets, and planetary rotation/axial tilt
for the globes themselves (ring tilt only). The Metal backend is
present but unverified and not yet selectable in the GUI. See
[Limitations](#limitations).

## Moons

62 moons are simulated as full N-body bodies: every moon of the
eight planets for which JPL SSD publishes mean orbital elements
and a measured or estimable mass/radius exists in the sources
below. That is the honest meaning of "all moons" here: the
hundreds of tiny irregular satellites found by recent surveys,
most without reliable elements or masses, are **not** included,
and inventing data for them would be worse than omitting them.

| Parent | Moons simulated |
|---|---|
| Earth (1) | Luna |
| Mars (2) | Phobos, Deimos |
| Jupiter (17) | Metis, Adrastea, Amalthea, Thebe, Io, Europa, Ganymede, Callisto, Leda, Himalia, Lysithea, Elara, Ananke, Carme, Pasiphae, Sinope, Callirrhoe |
| Saturn (16) | Pan, Daphnis, Atlas, Prometheus, Pandora, Epimetheus, Janus, Mimas, Enceladus, Tethys, Dione, Rhea, Titan, Hyperion, Iapetus, Phoebe |
| Uranus (18) | Cordelia, Ophelia, Bianca, Cressida, Desdemona, Juliet, Portia, Rosalind, Cupid, Belinda, Perdita, Puck, Mab, Miranda, Ariel, Umbriel, Titania, Oberon |
| Neptune (8) | Naiad, Thalassa, Despina, Galatea, Larissa, Proteus, Triton, Nereid |

Data sources: JPL SSD Planetary Satellite Mean Elements
(<https://ssd.jpl.nasa.gov/sats/elem/sep.html>) for semi-major
axis, eccentricity, inclination, argument of periapsis, mean
anomaly and node at epoch (J2000 for most; 2025-01-01 for the
Uranus inner moons and 2020-01-01 for Nereid, kept as per-moon
epochs rather than back-propagated), JPL SSD Physical Parameters
for GM (mass = GM/G) and mean radius, and NASA NSSDC satellite
fact sheets for sidereal periods and small-moon masses/radii.
JPL warns mean elements are a precessing-ellipse fit, **not an
ephemeris**: expect degree-level phase accuracy, worse for
irregulars over decades. Reference planes differ per moon
(ecliptic, parent equator, or local Laplace plane); equatorial/
Laplace elements are oriented with the parent's IAU pole
direction, with the Laplace plane approximated by the equator.
Some small-moon masses are estimates and are flagged in
`src/data/moon_data.h`: Uranus inner moons from radius at
1,300 kg/m³, Callirrhoe order-of-magnitude only. Retrograde moons
(Triton, Phoebe, Jupiter's Pasiphae/Carme groups, …) orbit
retrograde through inclinations over 90°, as in reality.

Resonant/co-orbital dynamics (Io–Europa–Ganymede Laplace
resonance, Janus–Epimetheus orbit swaps, Prometheus–Pandora
chaos) are **not** faithfully reproduced: mean elements average
them out and the point-mass model has no J2 or tides. The moons
are in the right places on average, with the right periods and
masses, and they gravitate mutually — that is the claim, no more.

## Physics model

### Gravity

Each pair of bodies interacts through Newton's law of gravitation
with Plummer softening:

```
a_i = Σ_j  G · m_j · r_ij / (|r_ij|² + ε²)^(3/2)
```

where `r_ij` is the vector from body *i* to body *j*,
`G = 6.67430×10⁻¹¹ m³ kg⁻¹ s⁻²` (CODATA 2018), and the softening
length `ε = 10⁴ m` (10 km). Softening only regularises the force
at separations far below any orbital distance: even for Phobos
(9,376 km from Mars' centre) it changes the acceleration by only
~(ε/r)² ≈ 10⁻⁶ relative.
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
5 minutes. The fastest moons (Naiad/Metis, ~0.294-day periods)
then get roughly 85 steps per orbit and Mercury about 25,000. Over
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
(<https://nssdc.gsfc.nasa.gov/planetary/factsheet/>). Earth uses
the Earth/Moon barycentre elements as JPL publishes them, with
Earth and Luna then distributed about that state by mass; every
planet system is likewise distributed about its barycentre state.

JPL's nominal errors for this approximation over 1800–2050 reach
about 1,000 km (Mercury) to 1.5 million km (Saturn) in heliocentric
distance and up to 600 arcseconds in Saturn's longitude. After the
initial epoch, accuracy is further limited by the Newtonian model
itself: no relativity (Mercury's perihelion precession will be
wrong by the famous 43 arcseconds per century), no major
asteroids, no solar oblateness or radiation pressure, and no
parent-planet oblateness (J2), which shifts close-moon periods by
~0.25% (e.g. Janus) from their observed values. Within those limits the dynamics are honest:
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

Other options: `-DBUILD_TESTS=OFF`,
`-DENABLE_SANITIZERS=ON` for AddressSanitizer + UBSan builds, and
`-DWITH_METAL=ON` on macOS for the **unverified** Metal backend
(rejected at configure time on non-Apple platforms; see
`src/rendering/metal/README-metal.md`).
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
  --capture FILE       GUI: render, save a PNG/PPM frame, quit
  --capture-frames N   frames to render before capture (default 30)
  --msaa N             GUI: anti-aliasing samples 1/2/4/8 (default 4)
  --ray-tracing        GUI: ray-traced shadows if GPU supports it
  --planets-only       omit the 62 moons
  --all-bodies         console: list moons as well as planets
  --record-video FILE  GUI: record MP4 via ffmpeg, then quit
  --record-frames N    video frames to record (default 90)
  --record-fps N       video frame rate (default 30)
  --gamepad-device P   GUI: pin a gamepad evdev node (default:
                       scan /dev/input; a FIFO carrying a
                       synthetic evdev stream also works)
  --no-gamepad         GUI: disable gamepad input
  --gamepad-deadzone F GUI: stick deadzone 0..0.9 (default 0.15)
  --help               usage text
```

Examples:

```bash
# One year from J2000 in the console, with energy-drift report
./build/bin/SolarSystemSimulator --console --epoch 2000-01-01 --days 365.25

# GUI starting today, following Saturn (moons framed)
./build/bin/SolarSystemSimulator --follow Saturn

# Jupiter system with ray-traced shadows, screenshot to PNG
./build/bin/SolarSystemSimulator --follow Jupiter --ray-tracing \
    --capture jupiter.png --capture-frames 60

# Record a 2-second Saturn video (needs ffmpeg)
./build/bin/SolarSystemSimulator --follow Saturn --speed 2 \
    --record-video saturn.mp4 --record-frames 60 --record-fps 30

# Headless render check (software Vulkan works: Mesa lavapipe)
xvfb-run ./build/bin/SolarSystemSimulator --epoch 2026-12-15 \
    --speed 5 --distance 6 --capture frame.png --capture-frames 60
```

The console prints initial and final state tables (position in AU,
heliocentric distance, orbital speed; planets only unless
`--all-bodies`), total energy and momentum, and the relative
energy drift over the run. A simulated year with all 71 bodies
takes a few seconds (about 10⁵ leapfrog steps × 2,485 pairs).

## Controls

| Input | Action |
|---|---|
| Drag (left mouse) | Orbit camera around its target |
| Mouse wheel | Zoom in/out |
| View → Zoom In / Out / Reset | Zoom (Ctrl++ / Ctrl+- / Ctrl+0, also +/-/0 keys) |
| View → Show Moons / Trails | Toggle moon bodies and orbit trails |
| File → Take Screenshot | Save PNG/PPM (Ctrl+Shift+S) |
| File → Start/Stop Video Recording | Record MP4 via ffmpeg (Ctrl+Shift+R) |
| Render → Anti-Aliasing | MSAA Off / 2x / 4x / 8x (clamped to GPU) |
| Render → Ray-Traced Shadows | Toggle VK_KHR_ray_query shadows |
| Space | Play / pause |
| R | Reset to the epoch state |
| Speed slider | 0.01–365 simulated days per second (logarithmic) |
| Camera mode | Orbit / Follow body / Top-down |
| Body selector | Body for follow mode and the info panel |

Top-down mode looks along ecliptic north with ecliptic +x to the
right, so orbits run counter-clockwise on screen. Follow mode
tracks the selected body (the body selector lists moons indented
under their parent) while still allowing drag-orbit and zoom;
switching to it frames the planet plus its regular moon system
from the sunward side. Screenshots save the rendered frame as
PNG (or PPM by extension). Video recording captures PNG frames
and encodes MP4 (H.264) with ffmpeg when available; without
ffmpeg the frame sequence is kept and the status bar says so —
a video file is never faked.

### Steam Deck / gamepad controls

> **Unverified on real Steam Deck hardware.** This was developed
> and tested without a Deck: the mapping, deadzones, edge
> detection, auto-repeat and hotplug selection are unit-tested
> (`tests/gamepad_tests.cpp`), and the full GUI was driven by a
> synthetic evdev event stream over a FIFO through the same code
> path a real `/dev/input/event*` device uses, with captured
> frames inspected. That proves the software pipeline, not the
> Deck's actual device name, axis ranges or Desktop Mode
> behaviour. Reports from real hardware are very welcome.

Input is read natively from the Linux evdev interface
(`/dev/input/event*`, `linux/input.h`) — no Steam Input profile,
SDL or other dependency. (Qt 6 removed the Qt 5 Gamepad module,
and SDL would be a new runtime dependency for one device; evdev
needs neither.) Any gamepad the kernel exposes with the standard
Xbox-style code assignments works: the Steam Deck's built-in
controls as the kernel presents them, Xbox and PlayStation pads,
8BitDo, and similar. The GUI scans `/dev/input` about once a
second, picks a device that has at least an A/south button and a
left stick (preferring names that look like a Deck/Xbox/gamepad
controller, so keyboards, touchpads and mouse emulation are
ignored), and shows what it found in the status bar
(`Gamepad: <name>`, `Gamepad: none detected`, or a permission
hint). Disconnecting and reconnecting is handled; with no
controller the GUI works exactly as before, and
`--no-gamepad` disables scanning entirely. Connection and action
events are also logged to stderr (`[gamepad] ...`) for debugging.

| Control | Action |
|---|---|
| Left stick | Orbit camera around its target (1.8 rad/s at full deflection) |
| Right stick | Pan the view in the camera plane (0.8 × camera distance per second) |
| RT / LT (analog) | Zoom in / out (rate proportional to pull; both cancel) |
| A | Follow the selected body (frames it from the sunward side) |
| B | Back: unfollow, return to orbiting the Sun at 14 AU, pan cleared |
| X | Toggle moons (same as View → Show Moons) |
| Y | Toggle orbit trails (same as View → Show Orbit Trails) |
| LB / RB | Previous / next body (wraps; moons skipped while hidden; hold to repeat; reframes while following) |
| Start (Menu) | Pause / resume |
| Select (View) | Cycle camera mode Orbit → Follow → Top-down |
| L3 (left stick click) | Reset zoom |
| R3 (right stick click) | Reset pan |
| D-pad | Menus: ◀ ▶ open/switch top-level menu, ▲ ▼ move the highlight (any D-pad press opens the File menu first; ◀ opens Help). While a menu is open, **A activates** the highlighted entry, **B closes** the menu, other buttons are inert and sticks/triggers do not move the camera. Submenus (Render → Anti-Aliasing) open on A but are then mouse/keyboard territory |

Details: stick deadzones are radial (0.15 by default,
`--gamepad-deadzone F` to change; direction preserved, magnitude
rescaled so full deflection still reaches full rate), triggers
have a 0.05 deadzone, and all continuous motion is scaled by real
elapsed time, so it is frame-rate independent. Buttons act on the
press edge only, except D-pad and bumpers, which auto-repeat
after 0.40 s and then every 0.12 s while held. Digital trigger
buttons (pads without analog triggers) drive zoom at full rate.
The Steam/Guide button and the Deck's back buttons (L4/L5/R4/R5)
are not mapped. Simulation speed is reachable from the pad via
D-pad → View → Simulation Speed Up/Down.

#### SteamOS Desktop Mode notes

- Build as for any Linux GUI (below) and run the binary directly;
  no Steam Input configuration is needed or used. Add it as a
  non-Steam game only if you want it in Gaming Mode — that path is
  also unverified.
- Permissions: reading `/dev/input/event*` normally requires the
  user to be in the `input` group (or a udev rule granting access,
  e.g. `KERNEL=="event*", GROUP="input", MODE="0660"`). If a pad
  is present but unreadable, the status bar says so. On SteamOS
  the filesystem is read-only by default, so prefer group
  membership / existing udev rules over editing system files, and
  expect system changes to be wiped by SteamOS updates.
- Which node is the built-in controls depends on the kernel
  driver and whether Steam is running (Steam may present a
  virtual Xbox-style pad; without it, the kernel's own Deck
  controller device is what appears). Check
  `cat /proc/bus/input/devices` or the status bar for the name
  actually picked, and pin it with
  `--gamepad-device /dev/input/eventN` if the wrong device is
  chosen. If only keyboard/mouse emulation is exposed, no gamepad
  will be detected — that is a driver/Steam state issue, not
  something this program can see past.
- The same `--gamepad-device` flag accepts a FIFO carrying a
  synthetic evdev stream (default Xbox axis ranges), which is how
  CI and the test suite exercise the input path without hardware.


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
- Frame capture copies the swapchain image to RGBA pixels when
  the surface supports `TRANSFER_SRC`; the GUI saves PNG/PPM
  screenshots and PNG frame sequences for video from the same
  path, which is how the renderer is visually verified in CI.
- MSAA anti-aliasing (Off/2x/4x/8x, default 4x, clamped to the
  device's colour+depth sample counts): multisampled colour and
  depth attachments resolved into the swapchain image. Changing
  it recreates the swapchain.
- Optional ray-traced shadows (`--ray-tracing`, Render menu):
  when the device exposes `VK_KHR_ray_query` +
  `VK_KHR_acceleration_structure` and the corresponding features,
  a unit-sphere BLAS is instanced per body in a per-frame TLAS
  and the body fragment shader (`shaders/body_rt.frag`) traces a
  shadow ray from each lit point toward the Sun — eclipses and
  moon shadows are real occlusion, not a texture trick. Without
  support the toggle is disabled with an explanation and the
  raster path is used. Verified on Mesa lavapipe (software ray
  tracing, including a moon shadow captured on Jupiter); real RT
  hardware is unverified by the maintainer.
- Apple Metal backend (`src/rendering/metal/`): a complete
  draft backend mirroring this renderer (instanced lit spheres,
  rings, trails, starfield, MSAA, capture), build-gated behind
  `-DWITH_METAL=ON` on macOS only. **UNVERIFIED**: it was written
  on Linux with no Apple SDK and has never been compiled, linked
  or run; it is not yet selectable in the GUI. See
  `src/rendering/metal/README-metal.md` for integration and a
  first-run checklist before trusting it.
- Validation layers are opt-in (`--validation`) and only requested
  if actually installed; requesting a missing layer would make
  instance creation fail on machines without the Vulkan SDK.

Visual scale, stated plainly: positions and distances are true AU
scale. Display radii are `0.30 AU` for the Sun and
`0.045 AU · sqrt(R/R⊕)` capped at `0.15 AU` for planets (Mercury
≈0.028 AU, Earth 0.045 AU, Jupiter 0.15 AU) at system scale, and
shrink toward true size as the camera zooms into a planet system
(distance-aware scaling), so moons orbit outside the rendered
planet instead of inside it. Moon display radii cap at 0.015 AU.
Rings use the real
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
  data/moon_data.*          62 moons: JPL mean elements, masses,
                            parent-relative state vectors
  physics/planet.*          one body; gravity + energy of a pair
  physics/nbody.*           leapfrog integrator, barycentric
                            initialisation, diagnostics
  rendering/camera.*        orbit/follow/top-down camera, scene
                            frame mapping, visual size scale
  rendering/scene.h         Vulkan-free scene description
  rendering/vulkan_renderer.*  Vulkan renderer (MSAA, ray query)
  rendering/metal/          Apple Metal backend (UNVERIFIED)
  rendering/shaders_spv.h   embedded SPIR-V (generated)
  gui/main_window.*         window, time model, trails, input
  gui/control_panel.*       playback/speed/camera/stats panel
  gui/vulkan_window.*       QWindow + QVulkanInstance host
  input/gamepad_state.*     pure gamepad mapping: evdev parsing,
                            deadzones, edges/repeat, intent,
                            hotplug device selection (tested)
  input/evdev_gamepad.*     Linux evdev backend: /dev/input scan,
                            hotplug, non-blocking reads (stub
                            off Linux)
  utils/                    constants, Vector3D, Matrix4x4
shaders/                    GLSL sources for the embedded SPIR-V
tests/physics_tests.cpp     known-answer physics tests
tests/gamepad_tests.cpp     hardware-free gamepad tests
```

The physics core (`solar_core` CMake target: data, physics, camera,
gamepad mapping, maths) has no Qt or Vulkan dependency, which is what makes the
headless build and the test suite dependency-free. The GUI time
model advances the simulator by real elapsed time × speed, capped
at 2 simulated days per tick (576 five-minute steps with moons)
so a stalled frame cannot cause a catch-up burst and the frame
rate stays usable at high requested speeds; statistics refresh
at 4 Hz because they are O(N²)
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
- Moons: 62 in the data set, Luna/Io distances, Triton retrograde,
  Phobos/Io still bound and energy conserved over 30 days with
  moons, planets-only mode has 9 bodies; camera zoom in/out/clamp.
- Leapfrog time-reversibility over 90 days.
- Input validation: NaN advance, zero step, negative max step and
  exceeding the 1,000-body cap are all rejected.
- Calendar ↔ Julian-date round trip, and Vulkan clip-space
  projection conventions (centre, up, right, depth range).

`tests/gamepad_tests.cpp` covers the gamepad pipeline without
hardware: axis normalisation, radial/trigger deadzones, evdev
parsing (sticks, triggers, hat and button D-pads, digital-trigger
fallback, autorepeat), action mapping for every button, edge
detection and auto-repeat timing, disconnect/reconnect state,
hotplug device selection (keyboard/touchpad rejected, Deck/Xbox
preferred, permission-denied handled), camera pan, and — on
Linux — a synthetic evdev FIFO driven through the real backend
(connect, split-record reassembly, disconnect, reconnect).

CI (`.github/workflows/ci.yml`) runs three jobs on every push and
pull request: headless build + tests + one-year console smoke test;
ASan/UBSan build + tests; and Qt+Vulkan build + tests + rendered
captures under Xvfb with Mesa lavapipe software Vulkan (MSAA PNG
capture, ray-traced Jupiter capture, ffmpeg MP4 recording, and a
synthetic-gamepad FIFO driving body cycling, follow, orbit, zoom
and pause during a capture). The
renderer has additionally been visually verified during
development by capturing frames (system view, Jupiter with
Galilean moons and a ray-traced moon shadow, Earth–Luna, Saturn
video frame) and inspecting them; it has not yet been run on a
physical discrete GPU by the maintainer, so driver-specific
behaviour there (including hardware ray tracing) is unverified —
reports welcome. The Metal backend is unverified entirely.

## Limitations

- Newtonian gravity only: no general relativity, so Mercury's
  perihelion precession is missing its relativistic 43″/century.
- No asteroids/comets, no collisions, no tides, no radiation
  pressure, no planetary rotation or globe axial tilt, no
  textures. Moon data covers the 62 moons with reliable elements
  (see [Moons](#moons)); hundreds of tiny irregulars are omitted.
  No parent J2 oblateness, so close-moon periods drift ~0.25%
  from observed and resonant dynamics are not faithful.
- Initial conditions are JPL approximate elements (see accuracy
  notes above); the integrator faithfully evolves those initial
  conditions, it cannot make them more accurate than they are.
- Dates use UTC in place of TT/TDB; the ~69-second offset is far
  below the elements' accuracy and is ignored deliberately.
- The force loop is O(N²) with a 1,000-body cap. That is the right
  trade-off for 71 bodies (2,485 pairs); Barnes–Hut or GPU compute
  would only matter with thousands of asteroids, at which point a
  structure-of-arrays layout and OpenMP over bodies is the honest
  first step (see [OPTIMIZATIONS.md](OPTIMIZATIONS.md)).

- Gamepad support is unverified on a real Steam Deck (and on real
  gamepads generally): it is verified against synthetic evdev
  streams and the documented evdev code assignments only. See
  [Steam Deck / gamepad controls](#steam-deck--gamepad-controls).

## Development

Regenerating the embedded SPIR-V after editing shaders:

```bash
for s in shaders/*.vert shaders/*.frag; do
  glslangValidator -V --target-env vulkan1.2 "$s" -o "$s.spv"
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
for name in ["body_vert", "body_frag", "body_rt_frag", "trail_vert", "trail_frag"]:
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
