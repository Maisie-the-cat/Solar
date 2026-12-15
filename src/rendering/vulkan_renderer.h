#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// A complete, self-contained Vulkan renderer for the solar system
// scene: Sun and planets as lit spheres, Saturn/Uranus rings as
// alpha-blended annuli, and orbit trails as fading line strips.
//
// The renderer does not own the VkInstance or VkSurfaceKHR (Qt's
// QVulkanInstance/QWindow own those); it owns everything from the
// logical device down: swapchain, depth buffer, render pass,
// pipelines, descriptor sets, geometry buffers, command buffers
// and synchronisation objects. All handles are value-initialised
// to VK_NULL_HANDLE and destroyed in reverse order of creation.
// Every VkResult is checked; failures throw std::runtime_error
// with the failing call and result code.
//
// Scene units are astronomical units. Real planetary radii at real
// distances would be invisible (Earth's radius is 4.3e-5 AU), so
// body sizes use the documented visual scale in visualRadiusAu();
// positions and distances are to scale, sizes are not. The README
// states this plainly.

#include "../utils/vector3d.h"
#include "camera.h"
#include "scene.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <vector>

// One captured frame, RGBA8, row-major, top row first.
struct CaptureFrame {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;
};

class VulkanRenderer {
public:
    // `instance` and `surface` must outlive the renderer.
    VulkanRenderer(VkInstance instance, VkSurfaceKHR surface);
    ~VulkanRenderer();
    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;

    // Notify of a new surface size (pixels). Swapchain recreation
    // happens lazily on the next drawFrame().
    void resize(std::uint32_t width, std::uint32_t height);

    // Draw one frame. Returns false if the frame was skipped
    // because the swapchain was out of date / the window is
    // minimised; the caller should simply call again next tick.
    // If `capture` is non-null, the rendered frame is copied into
    // it as RGBA8 (screenshots/video; requires TRANSFER_SRC
    // swapchain usage, requested when the surface supports it).
    bool drawFrame(const Camera& camera,
                   const std::vector<RenderBody>& bodies,
                   const std::vector<RenderTrail>& trails,
                   const Vector3D& lightPosAu,
                   CaptureFrame* capture = nullptr);

    std::string deviceName() const { return deviceName_; }
    bool captureSupported() const { return captureSupported_; }

    // Anti-aliasing: requested MSAA sample count (1 = off, 2/4/8).
    // Clamped to what the device supports for colour+depth;
    // changing it recreates the swapchain on the next frame.
    void setMsaaSamples(int samples);
    int msaaSamples() const;
    int maxMsaaSamples() const { return maxMsaaSamples_; }

    // Optional ray tracing (VK_KHR_ray_query shadow rays toward
    // the Sun, giving true eclipses/shadowing between bodies).
    // Supported only when the device exposes the ray-query and
    // acceleration-structure extensions and features; otherwise
    // the raster path is used and the toggle is disabled in the
    // GUI with an explanation. Verified on Mesa lavapipe (software
    // ray tracing); real RT hardware behaviour is unverified here.
    bool rayTracingSupported() const { return rayTracingSupported_; }
    bool rayTracingEnabled() const {
        return rayTracingSupported_ && rayTracingEnabled_;
    }
    void setRayTracingEnabled(bool enabled) {
        rayTracingEnabled_ = enabled;
    }

    // Documented visual size scale: Sun 0.30 AU; planets
    // 0.045 AU * sqrt(R / R_earth), capped at 0.15 AU. Mercury is
    // therefore ~0.028 AU and Jupiter ~0.15 AU in radius -- hugely
    // exaggerated versus reality, deliberately, so bodies are
    // visible at system scale. Positions remain true to scale.
    static double visualRadiusAu(double meanRadiusKm, bool emissive);

private:
    struct Buffer {
        VkBuffer handle = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkDeviceSize size = 0;
        void* mapped = nullptr;
    };

    void pickPhysicalDevice();
    void createLogicalDevice();
    void createSwapchain();
    void destroySwapchain();
    void createDescriptorSetLayout();
    void createPipelines();
    void createGeometry();
    void createUniformBuffers();
    void createDescriptorPoolAndSets();
    void createCommandPoolAndBuffers();
    void createSyncObjects();
    void destroySyncObjects();
    void recreateSwapchain();

    Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                        VkMemoryPropertyFlags properties);
    void destroyBuffer(Buffer& buffer);
    Buffer uploadGeometry(const void* data, VkDeviceSize size,
                          VkBufferUsageFlags usage);
    std::uint32_t findMemoryType(std::uint32_t typeFilter,
                                 VkMemoryPropertyFlags properties);
    VkShaderModule createShaderModule(const std::uint32_t* code,
                                      std::size_t sizeBytes);
    void recordCommandBuffer(VkCommandBuffer cmd, std::uint32_t imageIndex,
                             const Camera& camera,
                             const std::vector<RenderBody>& bodies,
                             const std::vector<RenderTrail>& trails,
                             const Vector3D& lightPosAu, bool capture);
    void readCapturePixels(CaptureFrame& capture);
    void createRayTracingResources();
    void destroyRayTracingResources();
    void buildTopLevelAccelerationStructure(
        VkCommandBuffer cmd, const std::vector<RenderBody>& bodies);
    VkDeviceAddress bufferDeviceAddress(VkBuffer buffer);

    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    std::string deviceName_;
    std::uint32_t graphicsFamily_ = 0;
    std::uint32_t presentFamily_ = 0;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    VkQueue presentQueue_ = VK_NULL_HANDLE;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swapchainFormat_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{0, 0};
    std::uint32_t requestedWidth_ = 0;
    std::uint32_t requestedHeight_ = 0;
    bool swapchainDirty_ = true;
    bool captureSupported_ = false;
    std::vector<VkImage> swapchainImages_;
    std::vector<VkImageView> swapchainViews_;
    std::vector<VkFramebuffer> framebuffers_;

    VkImage msaaColorImage_ = VK_NULL_HANDLE;
    VkDeviceMemory msaaColorMemory_ = VK_NULL_HANDLE;
    VkImageView msaaColorView_ = VK_NULL_HANDLE;
    VkSampleCountFlagBits sampleCount_ = VK_SAMPLE_COUNT_4_BIT;
    int requestedMsaaSamples_ = 4;
    int maxMsaaSamples_ = 1;

    VkImage depthImage_ = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory_ = VK_NULL_HANDLE;
    VkImageView depthView_ = VK_NULL_HANDLE;
    VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;

    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline bodyPipeline_ = VK_NULL_HANDLE;
    VkPipeline bodyRtPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout bodyRtPipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout rtDescriptorLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool rtDescriptorPool_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> rtDescriptorSets_;

    // Ray tracing (all null unless rayTracingSupported_).
    bool rayTracingSupported_ = false;
    bool rayTracingEnabled_ = false;
    struct AccelStruct {
        VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
        Buffer buffer;
    };
    AccelStruct blas_;
    // Per-frame-in-flight TLAS/instances/scratch: rebuilding a
    // shared TLAS while the previous frame's ray queries still
    // read it is a data race (observed as a lavapipe segfault).
    static constexpr std::uint32_t kRtFrames = 2;
    AccelStruct tlas_[kRtFrames];
    Buffer rtSphereVertices_, rtSphereIndices_;
    std::uint32_t rtSphereIndexCount_ = 0;
    Buffer tlasInstances_[kRtFrames];
    Buffer tlasScratch_[kRtFrames];
    std::size_t tlasInstanceCapacity_ = 0;
    // Extension entry points (loaded when supported).
    PFN_vkCreateAccelerationStructureKHR vkCreateAccel_ = nullptr;
    PFN_vkDestroyAccelerationStructureKHR vkDestroyAccel_ = nullptr;
    PFN_vkGetAccelerationStructureBuildSizesKHR vkGetAccelBuildSizes_ =
        nullptr;
    PFN_vkCmdBuildAccelerationStructuresKHR vkCmdBuildAccel_ = nullptr;
    PFN_vkGetAccelerationStructureDeviceAddressKHR vkGetAccelAddress_ =
        nullptr;
    VkPipeline ringPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout trailPipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline trailPipeline_ = VK_NULL_HANDLE;
    VkPipeline starPipeline_ = VK_NULL_HANDLE;

    Buffer sphereVertices_, sphereIndices_;
    std::uint32_t sphereIndexCount_ = 0;
    Buffer ringVertices_, ringIndices_;
    std::uint32_t ringIndexCount_ = 0;
    Buffer trailVertices_;
    Buffer starVertices_;
    std::uint32_t starVertexCount_ = 0;
    std::size_t trailCapacityVertices_ = 0;

    static constexpr std::uint32_t kFramesInFlight = 2;
    std::vector<Buffer> uniformBuffers_;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> descriptorSets_;

    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> commandBuffers_;
    std::vector<VkSemaphore> imageAvailable_;
    std::vector<VkSemaphore> renderFinished_;  // per swapchain image
    std::vector<VkFence> inFlightFences_;
    std::vector<VkFence> imagesInFlight_;
    std::uint32_t currentFrame_ = 0;

    Buffer captureBuffer_;
};
