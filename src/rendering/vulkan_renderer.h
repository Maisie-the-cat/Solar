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
    // If capturePpmPath is non-empty, the rendered frame is also
    // written to that path as a binary PPM (used for automated
    // visual verification; requires TRANSFER_SRC swapchain usage,
    // which is requested when the surface supports it).
    bool drawFrame(const Camera& camera,
                   const std::vector<RenderBody>& bodies,
                   const std::vector<RenderTrail>& trails,
                   const Vector3D& lightPosAu,
                   const std::string& capturePpmPath = "");

    std::string deviceName() const { return deviceName_; }
    bool captureSupported() const { return captureSupported_; }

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
    void writeCapturePpm(const std::string& path);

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

    VkImage depthImage_ = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory_ = VK_NULL_HANDLE;
    VkImageView depthView_ = VK_NULL_HANDLE;
    VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;

    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline bodyPipeline_ = VK_NULL_HANDLE;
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
