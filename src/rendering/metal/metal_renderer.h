#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// *** UNVERIFIED ***
// This Metal backend was written on a Linux machine with no Apple
// SDK, no Metal compiler and no macOS hardware. It has never been
// compiled, linked or run. Treat every line as a draft to be
// checked on a real Mac before trusting it. See README-metal.md
// in this directory for integration steps and a first-run
// checklist.
//
// A Metal renderer for the solar system scene, mirroring
// VulkanRenderer (../vulkan_renderer.h): Sun and planets as lit
// instanced spheres, Saturn/Uranus rings as alpha-blended annuli,
// orbit trails as fading line strips, and a deterministic
// background starfield. Same scene units (AU), same visual size
// scale, same shading formulas, same deep-space clear colour.
//
// This header is deliberately pure C++ (no Objective-C types) so
// ordinary C++ / Qt translation units can include it. The
// implementation is Objective-C++ in metal_renderer.mm, behind a
// pimpl. It must be compiled with ARC (-fobjc-arc); see
// README-metal.md.
//
// Threading: like the Vulkan backend, all calls must come from
// the GUI/main thread that owns the view. drawFrame() may block
// briefly when all frames in flight are still on the GPU.

#include "../../utils/vector3d.h"
#include "../camera.h"
#include "../scene.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class MetalRenderer {
public:
    struct Options {
        // Requested MSAA sample count (1, 2, 4 or 8). Clamped
        // down to the highest count the device supports for
        // colour+depth textures; sampleCount() reports the
        // result. 1 disables MSAA. The Vulkan backend currently
        // renders without MSAA, so 4 here is a (small) visual
        // difference, not a mirror.
        std::uint32_t sampleCount = 4;
    };

    // `nsView` is an NSView* (passed as void* to keep this header
    // Objective-C-free). The renderer borrows the view: it does
    // not retain it. If the view's layer is already a
    // CAMetalLayer it is reused; otherwise a new CAMetalLayer is
    // created and installed as the view's layer (wantsLayer is
    // set). Either way the layer's device, pixel format
    // (BGRA8Unorm_sRGB, mirroring the Vulkan sRGB swapchain) and
    // framebufferOnly=NO (needed for capture readback) are set
    // by the renderer.
    //
    // Throws std::runtime_error if there is no Metal device, the
    // shader library fails to compile, or pipeline/buffer
    // creation fails; std::invalid_argument if nsView is null.
    explicit MetalRenderer(void* nsView);
    MetalRenderer(void* nsView, Options options);
    ~MetalRenderer();
    MetalRenderer(const MetalRenderer&) = delete;
    MetalRenderer& operator=(const MetalRenderer&) = delete;
    MetalRenderer(MetalRenderer&&) = delete;
    MetalRenderer& operator=(MetalRenderer&&) = delete;

    // Notify of a new drawable size in *pixels* (points *
    // backing scale factor, e.g. QWindow size() *
    // devicePixelRatio() as in vulkan_window.cpp). Sets the
    // layer's drawableSize; depth/MSAA attachments are recreated
    // lazily on the next drawFrame() at the drawable's actual
    // size, which is treated as authoritative.
    void resize(std::uint32_t width, std::uint32_t height);

    // Draw one frame and present it. Signature mirrors
    // VulkanRenderer::drawFrame(). Returns false if the frame
    // was skipped (zero size, or no drawable available); the
    // caller should simply call again next tick.
    //
    // If capturePpmPath is non-empty, the rendered frame is also
    // written to that path as a binary PPM (P6), for automated
    // visual verification. Capture blits the drawable to a shared
    // staging texture and waits for GPU completion, so that one
    // frame is fully synchronous. Throws std::runtime_error on
    // capture/IO failure. UNVERIFIED: row order and channel order
    // of the PPM have not been checked against a real frame.
    bool drawFrame(const Camera& camera,
                   const std::vector<RenderBody>& bodies,
                   const std::vector<RenderTrail>& trails,
                   const Vector3D& lightPosAu,
                   const std::string& capturePpmPath = "");

    std::string deviceName() const;
    // Actual MSAA sample count after clamping (see Options).
    std::uint32_t sampleCount() const;
    // Capture is implemented (see drawFrame) but UNVERIFIED.
    bool captureSupported() const { return true; }

    // Same documented visual size scale as the Vulkan backend;
    // forwards to ::visualRadiusAu() in ../camera.h.
    static double visualRadiusAu(double meanRadiusKm, bool emissive);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
