# Metal renderer backend — UNVERIFIED

> **Status: written blind on Linux. Never compiled, linked or run.**
> There is no Apple SDK, Metal compiler or macOS hardware on the
> machine this was written on, so nothing here is tested. The code
> was written carefully against the documented Metal/AppKit APIs
> and mirrors the verified Vulkan backend, but the first build on
> a real Mac should be expected to surface compile errors and
> possibly visual bugs. Do not merge it into the main build until
> it has been built and visually checked on macOS (checklist at
> the bottom).

## What it is

An alternative rendering backend for macOS, mirroring
`../vulkan_renderer.h` / `shaders/body.*` / `shaders/trail.*`:

- Sun and planets as lit spheres — **instanced** (one indexed
  draw for all bodies; Vulkan uses push constants + one draw per
  body, same picture).
- Saturn/Uranus rings as alpha-blended annuli with the same
  banding formula, one instanced draw.
- Orbit trails as fading line strips, same alpha ramp
  (`0.08 + 0.55 * fade`, oldest → newest).
- Deterministic 2,500-star background field, same generator/seed
  as Vulkan, drawn as points.
- Same scene units (AU), visual size scale, deep-space clear
  colour, Lambert + ambient shading, emissive limb darkening.
- MSAA (default 4×, clamped to device support; Vulkan currently
  has none, so edges will look slightly smoother — set
  `Options::sampleCount = 1` for an exact match).
- PPM screenshot capture via blit to a shared staging texture,
  mirroring `VulkanRenderer::drawFrame(..., capturePpmPath)`.

## Files

| File | Purpose |
|---|---|
| `metal_renderer.h` | Pure C++ public interface (no ObjC types), pimpl |
| `metal_renderer.mm` | Objective-C++ implementation, ARC |
| `metal_shaders.h` | MSL source string, compiled at runtime |
| `README-metal.md` | This file |

Nothing outside this directory was changed. In particular
`CMakeLists.txt`, the GUI and the README do not know this backend
exists yet; integration is a deliberate, separate step (below).

## Interface

```cpp
#include "rendering/metal/metal_renderer.h"

MetalRenderer renderer(nsViewPointer);          // NSView*, as void*
renderer.resize(pixelWidth, pixelHeight);       // pixels, not points
bool ok = renderer.drawFrame(camera, bodies, trails, lightPosAu);
bool shot = renderer.drawFrame(camera, bodies, trails, lightPosAu,
                               "frame.ppm");    // + PPM capture
renderer.deviceName();   // e.g. "Apple M1" (unverified)
renderer.sampleCount();  // actual MSAA count after clamping
```

`drawFrame` has the same signature and return convention as
`VulkanRenderer::drawFrame`: `false` means "frame skipped, call
again next tick". Construction and capture failures throw
`std::runtime_error`; a null view throws `std::invalid_argument`.
All calls must be on the GUI/main thread. The view is borrowed
(`__weak`), never retained.

The constructor reuses the view's layer if it is already a
`CAMetalLayer`, otherwise creates one and installs it
(`wantsLayer = YES`). It sets the layer's device, pixel format
(`BGRA8Unorm_sRGB`, mirroring the Vulkan sRGB swapchain),
`framebufferOnly = NO` (required for capture readback; slight
performance cost) and `maximumDrawableCount = 3`.

### Qt hosting sketch (UNVERIFIED)

The Vulkan path uses a `QWindow` + `QVulkanInstance`. The Metal
equivalent would be a plain `QWindow` whose native view hosts the
layer. On macOS, `QWindow::winId()` returns an `NSView*` (per Qt
docs — confirm against the Qt version in use), so a
`MetalWindow` mirroring `src/gui/vulkan_window.{h,cpp}` would do
roughly:

```cpp
// In initialise(), after the window is created/exposed:
void* nsView = reinterpret_cast<void*>(winId());
renderer_ = std::make_unique<MetalRenderer>(nsView);

// In resizeEvent()/exposeEvent(), exactly like VulkanWindow:
const QSize pixelSize = size() * devicePixelRatio();
renderer_->resize(pixelSize.width(), pixelSize.height());
camera.setAspectRatio(double(pixelSize.width()) / pixelSize.height());

// In renderFrame(), light position = the Sun's scene position,
// as VulkanWindow::renderFrame derives it:
return renderer_->drawFrame(camera, bodies, trails, lightPos,
                            capturePpmPath);
```

Open questions only a Mac can answer:

- Does Qt's macOS `QWindow` tolerate its `NSView`'s layer being
  replaced with a `CAMetalLayer`, or does Qt reset/repaint over
  it? (If it fights back, options include a dedicated child
  `NSView` added via AppKit calls from a small `.mm` shim, or
  Qt's `QSurface::MetalSurface` surface type if the Qt version
  supports it — neither is implemented here.)
- Is `winId()` stable across expose/resize, or must the renderer
  be recreated when it changes?
- Contents scale: `resize()` sets `drawableSize` in pixels
  directly, so `contentsScale` should not matter, but confirm
  the image is sharp (not scaled) on a Retina display.

## CMake integration (not yet applied)

Proposed gating, following the existing `WITH_QT_GUI` /
`WITH_VULKAN` pattern in the top-level `CMakeLists.txt`
(requested features fail loudly, never silently drop):

```cmake
option(WITH_METAL "Build the Metal renderer (macOS only, requires WITH_QT_GUI)" OFF)

if(WITH_METAL AND NOT APPLE)
    message(FATAL_ERROR
        "WITH_METAL requires macOS (Metal does not exist on this "
        "platform). Use -DWITH_METAL=OFF.")
endif()
if(WITH_METAL AND NOT WITH_QT_GUI)
    message(FATAL_ERROR
        "WITH_METAL requires WITH_QT_GUI (Qt provides the window). "
        "Use -DWITH_QT_GUI=ON or -DWITH_METAL=OFF.")
endif()
if(WITH_METAL AND WITH_VULKAN)
    message(FATAL_ERROR
        "WITH_METAL and WITH_VULKAN are alternative backends; "
        "enable only one.")
endif()

if(WITH_METAL)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    target_sources(${PROJECT_NAME} PRIVATE
        src/gui/metal_window.cpp            # to be written, see above
        src/rendering/metal/metal_renderer.mm
    )
    # ARC is assumed throughout metal_renderer.mm.
    set_source_files_properties(
        src/rendering/metal/metal_renderer.mm
        PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_compile_definitions(${PROJECT_NAME} PRIVATE WITH_METAL)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        "-framework Metal"
        "-framework QuartzCore"
        "-framework Cocoa"
        "-framework Foundation")
endif()
```

Notes:

- `enable_language(OBJCXX)` (or adding `OBJCXX` to the
  `project(... LANGUAGES ...)` list) is required before CMake
  will compile `.mm` files. AppleClang is assumed.
- The GUI code (`main_window.cpp`) currently references
  `VulkanWindow` under `WITH_VULKAN`; a `WITH_METAL` branch
  selecting `MetalWindow` is part of the integration work, not
  done here.
- Minimum macOS: the code knowingly uses nothing newer than
  10.13 (`maximumDrawableCount`, `rasterSampleCount`). Setting
  `CMAKE_OSX_DEPLOYMENT_TARGET` to e.g. `11.0` would be a
  reasonable, explicit choice when integrating.
- Runtime MSL compilation (`newLibraryWithSource`) happens on
  every launch; it is simple and adequate here. Precompiling a
  `.metallib` with `xcrun metal`/`metallib` at build time is a
  possible later step, deliberately not done blind.

## Design decisions worth knowing

- **Projection**: `Camera::projectionMatrix()` targets Vulkan
  clip space (NDC y down, depth [0,1]). Metal is y up, depth
  [0,1], so `drawFrame` negates the y row of the view-projection
  matrix. No other change.
- **Winding**: that y-flip reverses on-screen winding relative
  to Vulkan. The sphere indices (copied from Vulkan) wind
  clockwise viewed from outside in a y-up frame, so the body
  pass uses `MTLWindingClockwise` front faces + back-face
  culling. **If planets render inside-out, flip this first.**
- **Frames in flight**: 3, each with its own uniform/instance/
  trail buffers (shared storage), throttled by a dispatch
  semaphore signalled in the command-buffer completion handler.
  Async GPU errors are `NSLog`ged; the capture path checks
  synchronously and throws.
- **Attachments**: depth (`Depth32Float`) and MSAA colour
  textures are recreated lazily when the drawable size changes;
  the drawable's actual size is authoritative, not the last
  `resize()` values.
- **Capture**: blit drawable → shared staging texture before
  presenting, `waitUntilCompleted`, `getBytes`, write P6 PPM
  (BGRA → RGB). Row order (top-first) and the staging texture's
  usage flags (`ShaderRead` as a blit destination) are
  **unverified** — the Metal validation layer will complain if
  the usage is wrong, and a flipped PPM is the tell for row
  order.

## First-run checklist on a Mac

1. Configure with `-DWITH_METAL=ON -DWITH_VULKAN=OFF` (after
   applying the CMake + GUI integration above) and build. Fix
   compile errors; expect some.
2. Run with Metal validation enabled
   (`MTL_DEBUG_LAYER=1` environment variable) and fix anything
   it reports — especially buffer/texture usage and the capture
   blit.
3. Visual check against the Vulkan build at the same camera:
   planets lit from the Sun side, night sides dark but visible,
   Sun limb-darkened, rings banded and translucent, trails
   fading with age, starfield present, nothing inside-out or
   upside-down, top-down mode orbits counter-clockwise.
4. Resize the window (including across Retina/non-Retina
   displays if available): no stretching, no crash, sharp image.
5. Capture a PPM and compare with a Vulkan capture: orientation,
   colours, dimensions.
6. Leave it running a few minutes: no semaphore stall, no
   drawable exhaustion, frame rate sane; check with Instruments
   / GPU capture if anything looks off.
7. Only then: remove the UNVERIFIED banners, update the main
   README, and consider CI on a macOS runner.
