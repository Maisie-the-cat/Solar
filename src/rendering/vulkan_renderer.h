#pragma once

#include "../physics/nbody.h"
#include "camera.h"
#include <vulkan/vulkan.h>
#include <vector>
#include <memory>
#include <string>

class VulkanRenderer {
public:
    // Constructor and destructor
    VulkanRenderer(uint32_t width, uint32_t height);
    ~VulkanRenderer();
    
    // Initialize Vulkan
    void initialize();
    
    // Clean up Vulkan resources
    void cleanup();
    
    // Render a frame
    void renderFrame(const NBodySimulator& simulator, const Camera& camera);
    
    // Resize the renderer
    void resize(uint32_t width, uint32_t height);
    
    // Get the Vulkan instance
    VkInstance getInstance() const;
    
    // Get the Vulkan device
    VkDevice getDevice() const;
    
    // Get the Vulkan physical device
    VkPhysicalDevice getPhysicalDevice() const;
    
    // Get the Vulkan queue
    VkQueue getQueue() const;
    
    // Get the swap chain extent
    VkExtent2D getSwapChainExtent() const;
    
    // Get the current frame index
    uint32_t getCurrentFrame() const;
    
    // Wait for device to be idle
    void waitIdle();
    
    // Create a buffer
    void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, 
                     VkMemoryPropertyFlags properties, VkBuffer& buffer, 
                     VkDeviceMemory& bufferMemory);
    
    // Copy buffer data
    void copyBuffer(VkBuffer srcBuffer, VkBuffer dstBuffer, VkDeviceSize size);
    
    // Create an image
    void createImage(uint32_t width, uint32_t height, VkFormat format, 
                    VkImageTiling tiling, VkImageUsageFlags usage,
                    VkMemoryPropertyFlags properties, VkImage& image,
                    VkDeviceMemory& imageMemory);
    
    // Create an image view
    VkImageView createImageView(VkImage image, VkFormat format, 
                               VkImageAspectFlags aspectFlags);
    
private:
    uint32_t width;
    uint32_t height;
    
    // Vulkan instance and device
    VkInstance instance;
    VkPhysicalDevice physicalDevice;
    VkDevice device;
    VkQueue queue;
    
    // Surface and swap chain
    VkSurfaceKHR surface;
    VkSwapchainKHR swapChain;
    std::vector<VkImage> swapChainImages;
    VkFormat swapChainImageFormat;
    VkExtent2D swapChainExtent;
    std::vector<VkImageView> swapChainImageViews;
    
    // Render pass
    VkRenderPass renderPass;
    
    // Pipeline
    VkPipelineLayout pipelineLayout;
    VkPipeline graphicsPipeline;
    
    // Framebuffers
    std::vector<VkFramebuffer> swapChainFramebuffers;
    
    // Command pools and buffers
    VkCommandPool commandPool;
    std::vector<VkCommandBuffer> commandBuffers;
    
    // Synchronization
    std::vector<VkSemaphore> imageAvailableSemaphores;
    std::vector<VkSemaphore> renderFinishedSemaphores;
    std::vector<VkFence> inFlightFences;
    uint32_t currentFrame;
    
    // Depth buffer
    VkImage depthImage;
    VkDeviceMemory depthImageMemory;
    VkImageView depthImageView;
    
    // Uniform buffers
    struct UniformBufferObject {
        Matrix4x4 model;
        Matrix4x4 view;
        Matrix4x4 projection;
    };
    
    std::vector<VkBuffer> uniformBuffers;
    std::vector<VkDeviceMemory> uniformBuffersMemory;
    
    // Descriptor sets
    VkDescriptorSetLayout descriptorSetLayout;
    VkDescriptorPool descriptorPool;
    std::vector<VkDescriptorSet> descriptorSets;
    
    // Vertex buffer for planets
    struct Vertex {
        Vector3D position;
        Vector3D color;
    };
    
    VkBuffer vertexBuffer;
    VkDeviceMemory vertexBufferMemory;
    
    // Index buffer
    VkBuffer indexBuffer;
    VkDeviceMemory indexBufferMemory;
    
    // Functions
    void createInstance();
    void createSurface();
    void pickPhysicalDevice();
    void createLogicalDevice();
    void createSwapChain();
    void createImageViews();
    void createRenderPass();
    void createDescriptorSetLayout();
    void createGraphicsPipeline();
    void createFramebuffers();
    void createCommandPool();
    void createCommandBuffers();
    void createDepthResources();
    void createUniformBuffers();
    void createDescriptorPool();
    void createDescriptorSets();
    void createVertexBuffer();
    void createIndexBuffer();
    void createSyncObjects();
    
    void recreateSwapChain();
    void cleanupSwapChain();
    
    // Helper functions
    static std::vector<char> readFile(const std::string& filename);
    VkShaderModule createShaderModule(const std::vector<char>& code);
    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties);
    VkFormat findSupportedFormat(const std::vector<VkFormat>& candidates, 
                                VkImageTiling tiling, VkFormatFeatureFlags features);
    VkFormat findDepthFormat();
    bool hasStencilComponent(VkFormat format);
    
    // Validation layers
    const std::vector<const char*> validationLayers = {
        "VK_LAYER_KHRONOS_validation"
    };
    
    // Device extensions
    const std::vector<const char*> deviceExtensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME
    };
    
    // Enable validation layers in debug mode
    bool enableValidationLayers;
};
