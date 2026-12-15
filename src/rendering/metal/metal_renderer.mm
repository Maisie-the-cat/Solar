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
// Assumptions (all to be confirmed on a Mac):
//   * Compiled as Objective-C++ with ARC (-fobjc-arc) and C++20.
//     All Objective-C object pointers below are strong references
//     managed by ARC, including those inside the C++ Impl struct
//     (ARC synthesises the necessary C++ constructors/destructors
//     for structs holding strong pointers). The NSView is __weak:
//     borrowed, never retained.
//   * macOS 10.13+ (CAMetalLayer maximumDrawableCount, runtime
//     MSL compilation). Nothing newer is knowingly used.
//   * All entry points are called from the GUI/main thread.
//
// Design notes, mirroring vulkan_renderer.cpp:
//   * Bodies and rings are drawn with instancing: one indexed
//     draw for all spheres, one for all rings, per-instance
//     model/colour/params in a buffer (the Vulkan backend uses
//     push constants and one draw per body; the picture is the
//     same).
//   * Three frames in flight, each with its own uniform /
//     instance / trail buffers in shared storage, throttled by a
//     dispatch semaphore signalled from the command buffer's
//     completion handler. Static geometry (sphere, ring, stars)
//     is also shared-storage for simplicity; private storage plus
//     a blit upload would be a later optimisation.
//   * MSAA (default 4x, clamped to device support) renders into
//     a multisample colour texture resolved into the drawable,
//     with a matching multisample Depth32Float texture. With
//     sampleCount==1 the drawable is the colour attachment
//     directly. Depth/MSAA textures are recreated lazily when
//     the drawable size changes; in-flight command buffers keep
//     the old textures alive via Metal's default retained
//     references.
//   * Capture (PPM) blits the drawable into a shared staging
//     texture before presenting, then waits for completion and
//     reads the bytes back. This is why the layer is created
//     with framebufferOnly=NO.
//   * Projection: Camera::projectionMatrix() targets Vulkan clip
//     space (NDC y down, depth [0,1]). Metal NDC is y up with
//     depth [0,1], so only the y row of the view-projection
//     matrix is negated. That y-flip also reverses triangle
//     winding on screen relative to Vulkan: the sphere index
//     order in createGeometry() (copied from the Vulkan backend)
//     winds clockwise viewed from outside in a y-up frame, so
//     the body pass sets frontFacingWinding to clockwise and
//     culls back faces. If bodies ever render inside-out on a
//     Mac, this is the first knob to check.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include "metal_renderer.h"

#include "../../utils/matrix4x4.h"
#include "metal_shaders.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr std::size_t kFramesInFlight = 3;
// Deep-space clear colour, identical to the Vulkan backend.
constexpr double kClearR = 0.008;
constexpr double kClearG = 0.010;
constexpr double kClearB = 0.022;
constexpr MTLPixelFormat kColorFormat = MTLPixelFormatBGRA8Unorm_sRGB;
constexpr MTLPixelFormat kDepthFormat = MTLPixelFormatDepth32Float;

[[noreturn]] void fail(const std::string& what, NSError* error) {
    std::string message = "Metal: " + what + " failed";
    if (error != nil) {
        const char* description =
            [[error localizedDescription] UTF8String];
        if (description != nullptr) {
            message += ": ";
            message += description;
        }
    }
    throw std::runtime_error(message);
}

void require(bool ok, const char* what, NSError* error = nil) {
    if (!ok) fail(what, error);
}

// C++ mirrors of the MSL structs in metal_shaders.h. Column-major
// float4x4 first, then float4s: no padding anywhere.
struct Uniforms {
    float viewProj[16];
    float cameraPos[4];
    float lightPos[4];
};
static_assert(sizeof(Uniforms) == 96, "Uniforms must match MSL layout");

struct Instance {
    float model[16];
    float color[4];
    float params[4];
};
static_assert(sizeof(Instance) == 96, "Instance must match MSL layout");

struct Vertex {
    float position[3];
    float normal[3];
};
static_assert(sizeof(Vertex) == 24, "Vertex stride for MTLVertexDescriptor");

struct TrailVertex {
    float position[3];
    float color[4];
};
static_assert(sizeof(TrailVertex) == 28,
              "TrailVertex stride for MTLVertexDescriptor");

id<MTLBuffer> makeBuffer(id<MTLDevice> device, const void* bytes,
                         std::size_t length, const char* what) {
    id<MTLBuffer> buffer =
        [device newBufferWithBytes:bytes
                            length:length
                           options:MTLResourceStorageModeShared];
    require(buffer != nil, what);
    return buffer;
}

id<MTLBuffer> makeBuffer(id<MTLDevice> device, std::size_t length,
                         const char* what) {
    id<MTLBuffer> buffer =
        [device newBufferWithLength:length
                            options:MTLResourceStorageModeShared];
    require(buffer != nil, what);
    return buffer;
}

// Grow a per-frame dynamic buffer if needed. Replacing the buffer
// object is safe while older frames are in flight: their command
// buffers retain the buffers they referenced.
void ensureCapacity(id<MTLDevice> device, id<MTLBuffer>& buffer,
                    std::size_t& capacityElements,
                    std::size_t neededElements, std::size_t elementSize,
                    const char* what) {
    if (neededElements <= capacityElements) return;
    const std::size_t newCapacity = std::max(neededElements * 2, std::size_t{64});
    buffer = makeBuffer(device, newCapacity * elementSize, what);
    capacityElements = newCapacity;
}

MTLVertexDescriptor* bodyVertexDescriptor() {
    MTLVertexDescriptor* descriptor = [MTLVertexDescriptor vertexDescriptor];
    descriptor.attributes[0].format = MTLVertexFormatFloat3;
    descriptor.attributes[0].offset = offsetof(Vertex, position);
    descriptor.attributes[0].bufferIndex = 0;
    descriptor.attributes[1].format = MTLVertexFormatFloat3;
    descriptor.attributes[1].offset = offsetof(Vertex, normal);
    descriptor.attributes[1].bufferIndex = 0;
    descriptor.layouts[0].stride = sizeof(Vertex);
    descriptor.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;
    return descriptor;
}

MTLVertexDescriptor* trailVertexDescriptor() {
    MTLVertexDescriptor* descriptor = [MTLVertexDescriptor vertexDescriptor];
    descriptor.attributes[0].format = MTLVertexFormatFloat3;
    descriptor.attributes[0].offset = offsetof(TrailVertex, position);
    descriptor.attributes[0].bufferIndex = 0;
    descriptor.attributes[1].format = MTLVertexFormatFloat4;
    descriptor.attributes[1].offset = offsetof(TrailVertex, color);
    descriptor.attributes[1].bufferIndex = 0;
    descriptor.layouts[0].stride = sizeof(TrailVertex);
    descriptor.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;
    return descriptor;
}

}  // namespace

struct MetalRenderer::Impl {
    struct FrameSlot {
        id<MTLBuffer> uniforms = nil;
        id<MTLBuffer> bodyInstances = nil;
        std::size_t bodyCapacity = 0;
        id<MTLBuffer> ringInstances = nil;
        std::size_t ringCapacity = 0;
        id<MTLBuffer> trailVertices = nil;
        std::size_t trailCapacity = 0;
    };

    __weak NSView* view = nil;
    CAMetalLayer* layer = nil;
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> queue = nil;
    std::string deviceName;
    std::uint32_t sampleCount = 1;

    id<MTLRenderPipelineState> bodyPipeline = nil;
    id<MTLRenderPipelineState> ringPipeline = nil;
    id<MTLRenderPipelineState> trailPipeline = nil;
    id<MTLRenderPipelineState> starPipeline = nil;
    id<MTLDepthStencilState> depthWriteState = nil;
    id<MTLDepthStencilState> depthNoWriteState = nil;

    id<MTLBuffer> sphereVertices = nil;
    id<MTLBuffer> sphereIndices = nil;
    std::uint32_t sphereIndexCount = 0;
    id<MTLBuffer> ringVertices = nil;
    id<MTLBuffer> ringIndices = nil;
    std::uint32_t ringIndexCount = 0;
    id<MTLBuffer> starVertices = nil;
    std::uint32_t starVertexCount = 0;

    // Attachments, (re)created lazily at the drawable's size.
    id<MTLTexture> depthTexture = nil;
    id<MTLTexture> msaaColorTexture = nil;  // nil when sampleCount == 1
    std::uint32_t attachmentWidth = 0;
    std::uint32_t attachmentHeight = 0;

    id<MTLTexture> captureTexture = nil;
    std::uint32_t captureWidth = 0;
    std::uint32_t captureHeight = 0;

    std::uint32_t requestedWidth = 0;
    std::uint32_t requestedHeight = 0;

    std::array<FrameSlot, kFramesInFlight> slots;
    std::size_t frameIndex = 0;
    dispatch_semaphore_t frameSemaphore = nullptr;
    id<MTLCommandBuffer> lastCommandBuffer = nil;

    void createPipelines();
    void createGeometry();
    void ensureAttachments(std::uint32_t width, std::uint32_t height);
    void ensureCaptureTexture(std::uint32_t width, std::uint32_t height);
    void writeCapturePpm(const std::string& path, std::uint32_t width,
                         std::uint32_t height);
};

void MetalRenderer::Impl::createPipelines() {
    NSError* error = nil;
    NSString* source =
        [NSString stringWithUTF8String:kSolarMetalShaderSource];
    require(source != nil, "shader source string");
    MTLCompileOptions* compileOptions = [[MTLCompileOptions alloc] init];
    id<MTLLibrary> library =
        [device newLibraryWithSource:source
                             options:compileOptions
                               error:&error];
    require(library != nil, "newLibraryWithSource (MSL compile)", error);

    auto function = [&](const char* name) {
        id<MTLFunction> fn =
            [library newFunctionWithName:
                         [NSString stringWithUTF8String:name]];
        require(fn != nil, name);
        return fn;
    };

    auto makePipeline = [&](const char* vertexName, const char* fragmentName,
                            MTLVertexDescriptor* vertexDescriptor,
                            bool blend) {
        MTLRenderPipelineDescriptor* descriptor =
            [[MTLRenderPipelineDescriptor alloc] init];
        descriptor.vertexFunction = function(vertexName);
        descriptor.fragmentFunction = function(fragmentName);
        descriptor.vertexDescriptor = vertexDescriptor;
        descriptor.rasterSampleCount = sampleCount;
        descriptor.depthAttachmentPixelFormat = kDepthFormat;
        MTLRenderPipelineColorAttachmentDescriptor* color =
            descriptor.colorAttachments[0];
        color.pixelFormat = kColorFormat;
        if (blend) {
            // Same blend state as the Vulkan ring/trail/star
            // pipelines: src-alpha / one-minus-src-alpha.
            color.blendingEnabled = YES;
            color.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
            color.destinationRGBBlendFactor =
                MTLBlendFactorOneMinusSourceAlpha;
            color.rgbBlendOperation = MTLBlendOperationAdd;
            color.sourceAlphaBlendFactor = MTLBlendFactorOne;
            color.destinationAlphaBlendFactor =
                MTLBlendFactorOneMinusSourceAlpha;
            color.alphaBlendOperation = MTLBlendOperationAdd;
        }
        NSError* pipelineError = nil;
        id<MTLRenderPipelineState> pipeline =
            [device newRenderPipelineStateWithDescriptor:descriptor
                                                   error:&pipelineError];
        require(pipeline != nil, "newRenderPipelineStateWithDescriptor",
                pipelineError);
        return pipeline;
    };

    bodyPipeline = makePipeline("bodyVertex", "bodyFragment",
                                bodyVertexDescriptor(), false);
    ringPipeline = makePipeline("bodyVertex", "bodyFragment",
                                bodyVertexDescriptor(), true);
    trailPipeline = makePipeline("trailVertex", "trailFragment",
                                 trailVertexDescriptor(), true);
    // Stars reuse the trail shaders; only the primitive type at
    // draw time differs, so this is a distinct state object with
    // identical settings (kept separate for clarity/future tweaks).
    starPipeline = makePipeline("trailVertex", "trailFragment",
                                trailVertexDescriptor(), true);

    auto makeDepthState = [&](bool write) {
        MTLDepthStencilDescriptor* descriptor =
            [[MTLDepthStencilDescriptor alloc] init];
        descriptor.depthCompareFunction = MTLCompareFunctionLess;
        descriptor.depthWriteEnabled = write ? YES : NO;
        id<MTLDepthStencilState> state =
            [device newDepthStencilStateWithDescriptor:descriptor];
        require(state != nil, "newDepthStencilStateWithDescriptor");
        return state;
    };
    depthWriteState = makeDepthState(true);
    depthNoWriteState = makeDepthState(false);
}

void MetalRenderer::Impl::createGeometry() {
    // Unit sphere, latitude/longitude grid. Identical to the
    // Vulkan backend, including index order (see winding note at
    // the top of this file).
    constexpr int kLatBands = 32;
    constexpr int kLonBands = 48;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    for (int lat = 0; lat <= kLatBands; ++lat) {
        const double theta = kPi * lat / kLatBands;  // 0 at +Y pole
        for (int lon = 0; lon <= kLonBands; ++lon) {
            const double phi = 2.0 * kPi * lon / kLonBands;
            const double x = std::sin(theta) * std::cos(phi);
            const double y = std::cos(theta);
            const double z = std::sin(theta) * std::sin(phi);
            vertices.push_back({{static_cast<float>(x),
                                 static_cast<float>(y),
                                 static_cast<float>(z)},
                                {static_cast<float>(x),
                                 static_cast<float>(y),
                                 static_cast<float>(z)}});
        }
    }
    for (int lat = 0; lat < kLatBands; ++lat) {
        for (int lon = 0; lon < kLonBands; ++lon) {
            const std::uint32_t a =
                static_cast<std::uint32_t>(lat * (kLonBands + 1) + lon);
            const std::uint32_t b = a + kLonBands + 1;
            indices.insert(indices.end(), {a, b, a + 1, b, b + 1, a + 1});
        }
    }
    sphereIndexCount = static_cast<std::uint32_t>(indices.size());
    sphereVertices = makeBuffer(device, vertices.data(),
                                vertices.size() * sizeof(Vertex),
                                "sphere vertex buffer");
    sphereIndices = makeBuffer(device, indices.data(),
                               indices.size() * sizeof(std::uint32_t),
                               "sphere index buffer");

    // Ring annulus in the XZ plane, inner radius 1.4 and outer
    // 2.3 in units of the body's visual radius, normal +Y.
    constexpr int kSegments = 128;
    constexpr float kInner = 1.4f;
    constexpr float kOuter = 2.3f;
    std::vector<Vertex> ringVerts;
    std::vector<std::uint32_t> ringIdx;
    for (int i = 0; i <= kSegments; ++i) {
        const double angle = 2.0 * kPi * i / kSegments;
        const float c = static_cast<float>(std::cos(angle));
        const float s = static_cast<float>(std::sin(angle));
        ringVerts.push_back({{kInner * c, 0.0f, kInner * s}, {0, 1, 0}});
        ringVerts.push_back({{kOuter * c, 0.0f, kOuter * s}, {0, 1, 0}});
    }
    for (int i = 0; i < kSegments; ++i) {
        const std::uint32_t a = 2u * static_cast<std::uint32_t>(i);
        ringIdx.insert(ringIdx.end(), {a, a + 2, a + 1, a + 1, a + 2, a + 3});
    }
    ringIndexCount = static_cast<std::uint32_t>(ringIdx.size());
    ringVertices = makeBuffer(device, ringVerts.data(),
                              ringVerts.size() * sizeof(Vertex),
                              "ring vertex buffer");
    ringIndices = makeBuffer(device, ringIdx.data(),
                             ringIdx.size() * sizeof(std::uint32_t),
                             "ring index buffer");

    // Deterministic background starfield on a 120 AU sphere
    // (display only; not to any physical scale). Same generator
    // and seed as the Vulkan backend, so the same stars appear.
    std::vector<TrailVertex> stars;
    std::uint32_t seed = 0x9e3779b9u;
    auto nextRandom = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<double>((seed >> 8) & 0xffffff) / 16777216.0;
    };
    for (int i = 0; i < 2500; ++i) {
        const double z = 2.0 * nextRandom() - 1.0;
        const double phi = 2.0 * kPi * nextRandom();
        const double r = std::sqrt(std::max(0.0, 1.0 - z * z));
        const float brightness =
            static_cast<float>(0.25 + 0.75 * nextRandom() * nextRandom());
        stars.push_back(
            {{static_cast<float>(120.0 * r * std::cos(phi)),
              static_cast<float>(120.0 * z),
              static_cast<float>(120.0 * r * std::sin(phi))},
             {brightness, brightness,
              static_cast<float>(brightness * (0.85 + 0.15 * nextRandom())),
              1.0f}});
    }
    starVertexCount = static_cast<std::uint32_t>(stars.size());
    starVertices = makeBuffer(device, stars.data(),
                              stars.size() * sizeof(TrailVertex),
                              "star vertex buffer");
}

void MetalRenderer::Impl::ensureAttachments(std::uint32_t width,
                                            std::uint32_t height) {
    if (depthTexture != nil && width == attachmentWidth &&
        height == attachmentHeight) {
        return;
    }
    auto makeTexture = [&](MTLPixelFormat format, const char* what) {
        MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:format
                                         width:width
                                        height:height
                                     mipmapped:NO];
        descriptor.usage = MTLTextureUsageRenderTarget;
        descriptor.storageMode = MTLResourceStorageModePrivate;
        if (sampleCount > 1) {
            descriptor.textureType = MTLTextureType2DMultisample;
            descriptor.sampleCount = sampleCount;
        }
        id<MTLTexture> texture =
            [device newTextureWithDescriptor:descriptor];
        require(texture != nil, what);
        return texture;
    };
    depthTexture = makeTexture(kDepthFormat, "depth texture");
    msaaColorTexture =
        sampleCount > 1 ? makeTexture(kColorFormat, "MSAA colour texture")
                        : nil;
    attachmentWidth = width;
    attachmentHeight = height;
}

void MetalRenderer::Impl::ensureCaptureTexture(std::uint32_t width,
                                               std::uint32_t height) {
    if (captureTexture != nil && width == captureWidth &&
        height == captureHeight) {
        return;
    }
    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:kColorFormat
                                     width:width
                                    height:height
                                 mipmapped:NO];
    // Blit destination + CPU readback. Shared storage so
    // getBytes works after waitUntilCompleted without a
    // synchronise step (capture is a rare, synchronous path).
    descriptor.usage = MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLResourceStorageModeShared;
    captureTexture = [device newTextureWithDescriptor:descriptor];
    require(captureTexture != nil, "capture staging texture");
    captureWidth = width;
    captureHeight = height;
}

void MetalRenderer::Impl::writeCapturePpm(const std::string& path,
                                          std::uint32_t width,
                                          std::uint32_t height) {
    std::vector<std::uint8_t> bgra(
        static_cast<std::size_t>(width) * height * 4);
    [captureTexture getBytes:bgra.data()
                 bytesPerRow:static_cast<NSUInteger>(width) * 4
                  fromRegion:MTLRegionMake2D(0, 0, width, height)
                 mipmapLevel:0];

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("Metal: cannot open capture path " + path);
    }
    out << "P6\n" << width << ' ' << height << "\n255\n";
    // Drawable format is BGRA; PPM wants RGB, top row first.
    // UNVERIFIED: row order has not been checked on hardware.
    std::vector<std::uint8_t> row(static_cast<std::size_t>(width) * 3);
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* src =
            bgra.data() + static_cast<std::size_t>(y) * width * 4;
        for (std::uint32_t x = 0; x < width; ++x) {
            row[x * 3 + 0] = src[x * 4 + 2];  // R
            row[x * 3 + 1] = src[x * 4 + 1];  // G
            row[x * 3 + 2] = src[x * 4 + 0];  // B
        }
        out.write(reinterpret_cast<const char*>(row.data()),
                  static_cast<std::streamsize>(row.size()));
    }
    if (!out) {
        throw std::runtime_error("Metal: failed writing capture to " + path);
    }
}

double MetalRenderer::visualRadiusAu(double meanRadiusKm, bool emissive) {
    return ::visualRadiusAu(meanRadiusKm, emissive);
}

MetalRenderer::MetalRenderer(void* nsView)
    : MetalRenderer(nsView, Options{}) {}

MetalRenderer::MetalRenderer(void* nsView, Options options)
    : impl_(std::make_unique<Impl>()) {
    if (nsView == nullptr) {
        throw std::invalid_argument("MetalRenderer: null NSView");
    }
    Impl& impl = *impl_;
    impl.view = (__bridge NSView*)nsView;

    impl.device = MTLCreateSystemDefaultDevice();
    require(impl.device != nil, "MTLCreateSystemDefaultDevice");
    const char* name = [[impl.device name] UTF8String];
    impl.deviceName = name != nullptr ? name : "unknown Metal device";

    // Clamp the requested MSAA count to what the device supports.
    std::uint32_t count = options.sampleCount;
    if (count != 1 && count != 2 && count != 4 && count != 8) {
        count = count < 2 ? 1 : 4;
    }
    while (count > 1 &&
           ![impl.device supportsTextureSampleCount:count]) {
        count /= 2;
    }
    impl.sampleCount = count;

    impl.queue = [impl.device newCommandQueue];
    require(impl.queue != nil, "newCommandQueue");

    // Reuse an existing CAMetalLayer if the host installed one;
    // otherwise create and install our own. NOTE: whether Qt's
    // macOS QWindow tolerates having its NSView's layer replaced
    // is UNVERIFIED -- see README-metal.md.
    CALayer* existing = impl.view.layer;
    if ([existing isKindOfClass:[CAMetalLayer class]]) {
        impl.layer = (CAMetalLayer*)existing;
    } else {
        impl.layer = [CAMetalLayer layer];
        impl.view.wantsLayer = YES;
        impl.view.layer = impl.layer;
    }
    impl.layer.device = impl.device;
    impl.layer.pixelFormat = kColorFormat;
    impl.layer.framebufferOnly = NO;  // capture blit/readback
    impl.layer.maximumDrawableCount = kFramesInFlight;

    impl.createPipelines();
    impl.createGeometry();
    for (Impl::FrameSlot& slot : impl.slots) {
        slot.uniforms =
            makeBuffer(impl.device, sizeof(Uniforms), "uniform buffer");
    }
    impl.frameSemaphore = dispatch_semaphore_create(
        static_cast<long>(kFramesInFlight));
    require(impl.frameSemaphore != nullptr, "dispatch_semaphore_create");
}

MetalRenderer::~MetalRenderer() {
    // The last submitted command buffer completing implies all
    // earlier ones on this (serial) queue have completed too, so
    // ARC releasing the Impl afterwards cannot free GPU resources
    // still in use. The view/layer are left untouched: the view
    // is borrowed and may already be gone.
    if (impl_ && impl_->lastCommandBuffer != nil) {
        [impl_->lastCommandBuffer waitUntilCompleted];
    }
}

std::string MetalRenderer::deviceName() const { return impl_->deviceName; }

std::uint32_t MetalRenderer::sampleCount() const {
    return impl_->sampleCount;
}

void MetalRenderer::resize(std::uint32_t width, std::uint32_t height) {
    impl_->requestedWidth = width;
    impl_->requestedHeight = height;
    if (width > 0 && height > 0) {
        impl_->layer.drawableSize =
            CGSizeMake(static_cast<CGFloat>(width),
                       static_cast<CGFloat>(height));
    }
}

bool MetalRenderer::drawFrame(const Camera& camera,
                              const std::vector<RenderBody>& bodies,
                              const std::vector<RenderTrail>& trails,
                              const Vector3D& lightPosAu,
                              const std::string& capturePpmPath) {
    Impl& impl = *impl_;
    if (impl.requestedWidth == 0 || impl.requestedHeight == 0) {
        return false;
    }
    const bool capture = !capturePpmPath.empty();

    // Throttle to kFramesInFlight; the completion handler below
    // signals. Every early return / throw after this point must
    // signal again -- the guard handles that until disarmed.
    dispatch_semaphore_wait(impl.frameSemaphore, DISPATCH_TIME_FOREVER);
    struct SemaphoreGuard {
        dispatch_semaphore_t semaphore;
        bool armed = true;
        ~SemaphoreGuard() {
            if (armed) dispatch_semaphore_signal(semaphore);
        }
    } guard{impl.frameSemaphore};

    id<CAMetalDrawable> drawable = [impl.layer nextDrawable];
    if (drawable == nil) {
        return false;  // guard signals
    }
    const std::uint32_t width =
        static_cast<std::uint32_t>(drawable.texture.width);
    const std::uint32_t height =
        static_cast<std::uint32_t>(drawable.texture.height);
    if (width == 0 || height == 0) {
        return false;
    }
    impl.ensureAttachments(width, height);
    if (capture) {
        impl.ensureCaptureTexture(width, height);
    }

    Impl::FrameSlot& slot = impl.slots[impl.frameIndex];
    impl.frameIndex = (impl.frameIndex + 1) % kFramesInFlight;

    // --- Fill per-frame buffers (shared storage: CPU writes are
    // visible to the GPU without an explicit flush on macOS). ---
    {
        // Vulkan clip space -> Metal clip space: negate the y row
        // (see header comment). Depth is [0,1] in both.
        Matrix4x4 viewProj = camera.viewProjectionMatrix();
        for (int col = 0; col < 4; ++col) {
            viewProj(1, col) = -viewProj(1, col);
        }
        Uniforms uniforms{};
        const auto floats = viewProj.toFloatArray();
        std::memcpy(uniforms.viewProj, floats.data(),
                    sizeof(uniforms.viewProj));
        const Vector3D cameraPos = camera.positionAu();
        uniforms.cameraPos[0] = static_cast<float>(cameraPos.x);
        uniforms.cameraPos[1] = static_cast<float>(cameraPos.y);
        uniforms.cameraPos[2] = static_cast<float>(cameraPos.z);
        uniforms.cameraPos[3] = 1.0f;
        uniforms.lightPos[0] = static_cast<float>(lightPosAu.x);
        uniforms.lightPos[1] = static_cast<float>(lightPosAu.y);
        uniforms.lightPos[2] = static_cast<float>(lightPosAu.z);
        uniforms.lightPos[3] = 1.0f;
        void* uniformDst = [slot.uniforms contents];
        require(uniformDst != nullptr, "uniform buffer contents");
        std::memcpy(uniformDst, &uniforms, sizeof(uniforms));
    }

    auto fillInstances = [&](const std::vector<Instance>& instances,
                             id<MTLBuffer>& buffer,
                             std::size_t& capacity, const char* what) {
        ensureCapacity(impl.device, buffer, capacity, instances.size(),
                       sizeof(Instance), what);
        if (!instances.empty()) {
            void* dst = [buffer contents];
            require(dst != nullptr, what);
            std::memcpy(dst, instances.data(),
                        instances.size() * sizeof(Instance));
        }
    };

    std::vector<Instance> bodyInstances;
    bodyInstances.reserve(bodies.size());
    std::vector<Instance> ringInstances;
    for (const RenderBody& body : bodies) {
        Instance instance{};
        const Matrix4x4 model =
            Matrix4x4::translation(body.scenePosAu) *
            Matrix4x4::scale(body.visualRadiusAu);
        const auto modelFloats = model.toFloatArray();
        std::memcpy(instance.model, modelFloats.data(),
                    sizeof(instance.model));
        instance.color[0] = static_cast<float>(body.color.x);
        instance.color[1] = static_cast<float>(body.color.y);
        instance.color[2] = static_cast<float>(body.color.z);
        instance.color[3] = 1.0f;
        instance.params[0] = body.emissive ? 1.0f : 0.0f;
        instance.params[1] = 0.0f;
        bodyInstances.push_back(instance);

        if (body.hasRings) {
            Instance ring{};
            const double tilt = body.ringTiltDegrees * kPi / 180.0;
            const Matrix4x4 ringModel =
                Matrix4x4::translation(body.scenePosAu) *
                Matrix4x4::rotationX(tilt) *
                Matrix4x4::scale(body.visualRadiusAu);
            const auto ringFloats = ringModel.toFloatArray();
            std::memcpy(ring.model, ringFloats.data(), sizeof(ring.model));
            ring.color[0] = static_cast<float>(body.color.x);
            ring.color[1] = static_cast<float>(body.color.y);
            ring.color[2] = static_cast<float>(body.color.z);
            ring.color[3] = static_cast<float>(body.ringOpacity);
            ring.params[0] = 0.0f;
            ring.params[1] = 1.0f;
            ringInstances.push_back(ring);
        }
    }
    fillInstances(bodyInstances, slot.bodyInstances, slot.bodyCapacity,
                  "body instance buffer");
    fillInstances(ringInstances, slot.ringInstances, slot.ringCapacity,
                  "ring instance buffer");

    std::size_t totalTrailVertices = 0;
    for (const RenderTrail& trail : trails) {
        totalTrailVertices += trail.pointsAu.size();
    }
    std::vector<std::pair<std::uint32_t, std::uint32_t>> trailDraws;
    if (totalTrailVertices > 0) {
        ensureCapacity(impl.device, slot.trailVertices, slot.trailCapacity,
                       totalTrailVertices, sizeof(TrailVertex),
                       "trail vertex buffer");
        auto* dst =
            static_cast<TrailVertex*>([slot.trailVertices contents]);
        require(dst != nullptr, "trail vertex buffer contents");
        std::uint32_t offset = 0;
        for (const RenderTrail& trail : trails) {
            const std::size_t n = trail.pointsAu.size();
            for (std::size_t i = 0; i < n; ++i) {
                const Vector3D& p = trail.pointsAu[i];
                // Alpha ramps from faint (oldest) to solid
                // (newest), as in the Vulkan backend.
                const float fade =
                    n > 1 ? static_cast<float>(i) /
                                static_cast<float>(n - 1)
                          : 1.0f;
                dst[offset + i] = {{static_cast<float>(p.x),
                                    static_cast<float>(p.y),
                                    static_cast<float>(p.z)},
                                   {static_cast<float>(trail.color.x),
                                    static_cast<float>(trail.color.y),
                                    static_cast<float>(trail.color.z),
                                    0.08f + 0.55f * fade}};
            }
            if (n >= 2) {
                trailDraws.emplace_back(offset,
                                        static_cast<std::uint32_t>(n));
            }
            offset += static_cast<std::uint32_t>(n);
        }
    }

    // --- Encode. ---
    id<MTLCommandBuffer> commandBuffer = [impl.queue commandBuffer];
    require(commandBuffer != nil, "commandBuffer");

    MTLRenderPassDescriptor* pass =
        [MTLRenderPassDescriptor renderPassDescriptor];
    MTLRenderPassColorAttachmentDescriptor* color =
        pass.colorAttachments[0];
    color.clearColor = MTLClearColorMake(kClearR, kClearG, kClearB, 1.0);
    color.loadAction = MTLLoadActionClear;
    if (impl.sampleCount > 1) {
        color.texture = impl.msaaColorTexture;
        color.resolveTexture = drawable.texture;
        color.storeAction = MTLStoreActionMultisampleResolve;
    } else {
        color.texture = drawable.texture;
        color.storeAction = MTLStoreActionStore;
    }
    pass.depthAttachment.texture = impl.depthTexture;
    pass.depthAttachment.clearDepth = 1.0;
    pass.depthAttachment.loadAction = MTLLoadActionClear;
    pass.depthAttachment.storeAction = MTLStoreActionDontCare;

    id<MTLRenderCommandEncoder> encoder =
        [commandBuffer renderCommandEncoderWithDescriptor:pass];
    require(encoder != nil, "renderCommandEncoderWithDescriptor");
    [encoder setViewport:MTLViewport{0.0, 0.0,
                                     static_cast<double>(width),
                                     static_cast<double>(height),
                                     0.0, 1.0}];
    [encoder setVertexBuffer:slot.uniforms offset:0 atIndex:1];
    [encoder setFragmentBuffer:slot.uniforms offset:0 atIndex:1];

    // Background stars, then orbit trails (depth-tested, no depth
    // write), then opaque bodies, then transparent rings -- the
    // Vulkan backend's order.
    if (impl.starVertexCount > 0) {
        [encoder setRenderPipelineState:impl.starPipeline];
        [encoder setDepthStencilState:impl.depthNoWriteState];
        [encoder setCullMode:MTLCullModeNone];
        [encoder setVertexBuffer:impl.starVertices offset:0 atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypePoint
                    vertexStart:0
                    vertexCount:impl.starVertexCount];
    }

    if (!trailDraws.empty()) {
        [encoder setRenderPipelineState:impl.trailPipeline];
        [encoder setDepthStencilState:impl.depthNoWriteState];
        [encoder setCullMode:MTLCullModeNone];
        [encoder setVertexBuffer:slot.trailVertices offset:0 atIndex:0];
        for (const auto& [first, count] : trailDraws) {
            [encoder drawPrimitives:MTLPrimitiveTypeLineStrip
                        vertexStart:first
                        vertexCount:count];
        }
    }

    if (!bodyInstances.empty()) {
        [encoder setRenderPipelineState:impl.bodyPipeline];
        [encoder setDepthStencilState:impl.depthWriteState];
        // Clockwise front faces: see winding note at top of file.
        [encoder setFrontFacingWinding:MTLWindingClockwise];
        [encoder setCullMode:MTLCullModeBack];
        [encoder setVertexBuffer:impl.sphereVertices offset:0 atIndex:0];
        [encoder setVertexBuffer:slot.bodyInstances offset:0 atIndex:2];
        [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                            indexCount:impl.sphereIndexCount
                             indexType:MTLIndexTypeUInt32
                           indexBuffer:impl.sphereIndices
                     indexBufferOffset:0
                         instanceCount:bodyInstances.size()];
    }

    if (!ringInstances.empty()) {
        [encoder setRenderPipelineState:impl.ringPipeline];
        [encoder setDepthStencilState:impl.depthNoWriteState];
        [encoder setCullMode:MTLCullModeNone];
        [encoder setVertexBuffer:impl.ringVertices offset:0 atIndex:0];
        [encoder setVertexBuffer:slot.ringInstances offset:0 atIndex:2];
        [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                            indexCount:impl.ringIndexCount
                             indexType:MTLIndexTypeUInt32
                           indexBuffer:impl.ringIndices
                     indexBufferOffset:0
                         instanceCount:ringInstances.size()];
    }

    [encoder endEncoding];

    if (capture) {
        id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];
        require(blit != nil, "blitCommandEncoder");
        [blit copyFromTexture:drawable.texture
                  sourceSlice:0
                  sourceLevel:0
                 sourceOrigin:MTLOriginMake(0, 0, 0)
                   sourceSize:MTLSizeMake(width, height, 1)
                    toTexture:impl.captureTexture
             destinationSlice:0
             destinationLevel:0
            destinationOrigin:MTLOriginMake(0, 0, 0)];
        [blit endEncoding];
    }

    [commandBuffer presentDrawable:drawable];

    dispatch_semaphore_t semaphore = impl.frameSemaphore;
    [commandBuffer addCompletedHandler:^(id<MTLCommandBuffer> completed) {
        if (completed.error != nil) {
            // Async GPU errors cannot be thrown to the caller;
            // log them. The capture path below also checks
            // synchronously and throws.
            NSLog(@"Solar MetalRenderer: command buffer error: %@",
                  completed.error);
        }
        dispatch_semaphore_signal(semaphore);
    }];
    guard.armed = false;  // completion handler owns the signal now
    impl.lastCommandBuffer = commandBuffer;
    [commandBuffer commit];

    if (capture) {
        [commandBuffer waitUntilCompleted];
        require(commandBuffer.error == nil, "capture frame execution",
                commandBuffer.error);
        impl.writeCapturePpm(capturePpmPath, width, height);
    }
    return true;
}
