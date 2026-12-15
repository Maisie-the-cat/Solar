// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "vulkan_renderer.h"

#include "../utils/matrix4x4.h"
#include "shaders_spv.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace {

[[noreturn]] void fail(const char* what, VkResult result) {
    throw std::runtime_error(std::string("Vulkan: ") + what +
                             " failed with VkResult " +
                             std::to_string(static_cast<int>(result)));
}

void check(VkResult result, const char* what) {
    if (result != VK_SUCCESS) fail(what, result);
}

constexpr double kPi = 3.14159265358979323846;

struct Vertex {
    float position[3];
    float normal[3];
};

struct TrailVertex {
    float position[3];
    float color[4];
};

struct UniformBufferObject {
    float viewProj[16];
    float cameraPos[4];
    float lightPos[4];
};

struct PushConstants {
    float model[16];
    float color[4];
    float params[4];
};

}  // namespace

double VulkanRenderer::visualRadiusAu(double meanRadiusKm, bool emissive) {
    return ::visualRadiusAu(meanRadiusKm, emissive);
}

VulkanRenderer::VulkanRenderer(VkInstance instance, VkSurfaceKHR surface)
    : instance_(instance), surface_(surface) {
    if (instance_ == VK_NULL_HANDLE || surface_ == VK_NULL_HANDLE) {
        throw std::invalid_argument("VulkanRenderer: null instance/surface");
    }
    pickPhysicalDevice();
    createLogicalDevice();
    createDescriptorSetLayout();
    // Render pass and pipelines depend on the swapchain format and
    // are created in createSwapchain().
    createGeometry();
    createUniformBuffers();
    createDescriptorPoolAndSets();
    if (rayTracingSupported_) createRayTracingResources();
    createCommandPoolAndBuffers();
    // Swapchain, framebuffers and sync objects are created lazily
    // once a non-zero size is known (first resize() call).
}

VulkanRenderer::~VulkanRenderer() {
    if (device_ == VK_NULL_HANDLE) return;
    vkDeviceWaitIdle(device_);
    destroySyncObjects();
    if (commandPool_ != VK_NULL_HANDLE)
        vkDestroyCommandPool(device_, commandPool_, nullptr);
    destroyBuffer(sphereVertices_);
    destroyBuffer(sphereIndices_);
    destroyBuffer(ringVertices_);
    destroyBuffer(ringIndices_);
    destroyBuffer(trailVertices_);
    destroyBuffer(starVertices_);
    destroyBuffer(captureBuffer_);
    destroyRayTracingResources();
    for (Buffer& b : uniformBuffers_) destroyBuffer(b);
    if (descriptorPool_ != VK_NULL_HANDLE)
        vkDestroyDescriptorPool(device_, descriptorPool_, nullptr);
    if (bodyPipeline_ != VK_NULL_HANDLE)
        vkDestroyPipeline(device_, bodyPipeline_, nullptr);
    if (bodyRtPipeline_ != VK_NULL_HANDLE)
        vkDestroyPipeline(device_, bodyRtPipeline_, nullptr);
    if (bodyRtPipelineLayout_ != VK_NULL_HANDLE)
        vkDestroyPipelineLayout(device_, bodyRtPipelineLayout_, nullptr);
    if (rtDescriptorPool_ != VK_NULL_HANDLE)
        vkDestroyDescriptorPool(device_, rtDescriptorPool_, nullptr);
    if (rtDescriptorLayout_ != VK_NULL_HANDLE)
        vkDestroyDescriptorSetLayout(device_, rtDescriptorLayout_, nullptr);
    if (ringPipeline_ != VK_NULL_HANDLE)
        vkDestroyPipeline(device_, ringPipeline_, nullptr);
    if (trailPipeline_ != VK_NULL_HANDLE)
        vkDestroyPipeline(device_, trailPipeline_, nullptr);
    if (starPipeline_ != VK_NULL_HANDLE)
        vkDestroyPipeline(device_, starPipeline_, nullptr);
    if (pipelineLayout_ != VK_NULL_HANDLE)
        vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
    if (trailPipelineLayout_ != VK_NULL_HANDLE)
        vkDestroyPipelineLayout(device_, trailPipelineLayout_, nullptr);
    if (descriptorLayout_ != VK_NULL_HANDLE)
        vkDestroyDescriptorSetLayout(device_, descriptorLayout_, nullptr);
    destroySwapchain();
    if (renderPass_ != VK_NULL_HANDLE)
        vkDestroyRenderPass(device_, renderPass_, nullptr);
    vkDestroyDevice(device_, nullptr);
}

void VulkanRenderer::pickPhysicalDevice() {
    std::uint32_t count = 0;
    check(vkEnumeratePhysicalDevices(instance_, &count, nullptr),
          "vkEnumeratePhysicalDevices");
    if (count == 0) {
        throw std::runtime_error("Vulkan: no physical devices found");
    }
    std::vector<VkPhysicalDevice> devices(count);
    check(vkEnumeratePhysicalDevices(instance_, &count, devices.data()),
          "vkEnumeratePhysicalDevices");

    int bestScore = -1;
    for (VkPhysicalDevice candidate : devices) {
        std::uint32_t familyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount,
                                                 nullptr);
        std::vector<VkQueueFamilyProperties> families(familyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount,
                                                 families.data());
        int graphics = -1, present = -1;
        for (std::uint32_t i = 0; i < familyCount; ++i) {
            if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
                graphics = static_cast<int>(i);
            VkBool32 canPresent = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(candidate, i, surface_,
                                                 &canPresent);
            if (canPresent) present = static_cast<int>(i);
        }
        if (graphics < 0 || present < 0) continue;

        std::uint32_t extCount = 0;
        vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extCount,
                                             nullptr);
        std::vector<VkExtensionProperties> exts(extCount);
        vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extCount,
                                             exts.data());
        bool hasSwapchain = false;
        bool hasRayQuery = false, hasAccel = false, hasDeferred = false;
        for (const auto& e : exts) {
            if (std::strcmp(e.extensionName,
                            VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0)
                hasSwapchain = true;
            if (std::strcmp(e.extensionName,
                            VK_KHR_RAY_QUERY_EXTENSION_NAME) == 0)
                hasRayQuery = true;
            if (std::strcmp(e.extensionName,
                            VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) == 0)
                hasAccel = true;
            if (std::strcmp(e.extensionName,
                            VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME) == 0)
                hasDeferred = true;
        }
        if (!hasSwapchain) continue;
        // Ray tracing needs the extensions AND the features.
        bool rtFeatures = false;
        if (hasRayQuery && hasAccel && hasDeferred) {
            VkPhysicalDeviceRayQueryFeaturesKHR rq{};
            rq.sType =
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
            VkPhysicalDeviceAccelerationStructureFeaturesKHR as{};
            as.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
            as.pNext = &rq;
            VkPhysicalDeviceVulkan12Features v12{};
            v12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
            v12.pNext = &as;
            VkPhysicalDeviceFeatures2 feats{};
            feats.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
            feats.pNext = &v12;
            vkGetPhysicalDeviceFeatures2(candidate, &feats);
            rtFeatures = rq.rayQuery && as.accelerationStructure &&
                         v12.bufferDeviceAddress;
        }
        const bool candidateRt = hasRayQuery && hasAccel && hasDeferred &&
                                 rtFeatures;

        std::uint32_t formatCount = 0, modeCount = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(candidate, surface_,
                                             &formatCount, nullptr);
        vkGetPhysicalDeviceSurfacePresentModesKHR(candidate, surface_,
                                                  &modeCount, nullptr);
        if (formatCount == 0 || modeCount == 0) continue;

        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(candidate, &props);
        int score = 0;
        switch (props.deviceType) {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: score = 400; break;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: score = 300; break;
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: score = 200; break;
            case VK_PHYSICAL_DEVICE_TYPE_CPU: score = 100; break;
            default: score = 50; break;
        }
        // Prefer RT-capable devices slightly at equal class.
        if (candidateRt) score += 10;
        if (score > bestScore) {
            bestScore = score;
            physicalDevice_ = candidate;
            deviceName_ = props.deviceName;
            graphicsFamily_ = static_cast<std::uint32_t>(graphics);
            presentFamily_ = static_cast<std::uint32_t>(present);
            rayTracingSupported_ = candidateRt;
            const VkSampleCountFlags counts =
                props.limits.framebufferColorSampleCounts &
                props.limits.framebufferDepthSampleCounts;
            maxMsaaSamples_ = 1;
            for (int n : {8, 4, 2}) {
                if (counts & static_cast<VkSampleCountFlags>(n)) {
                    maxMsaaSamples_ = n;
                    break;
                }
            }
        }
    }
    if (physicalDevice_ == VK_NULL_HANDLE) {
        throw std::runtime_error(
            "Vulkan: no device with graphics + present + swapchain support");
    }
}

void VulkanRenderer::createLogicalDevice() {
    const float priority = 1.0f;
    std::vector<VkDeviceQueueCreateInfo> queueInfos;
    const std::uint32_t families[2] = {graphicsFamily_, presentFamily_};
    for (int i = 0; i < 2; ++i) {
        if (i == 1 && families[1] == families[0]) break;
        VkDeviceQueueCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        info.queueFamilyIndex = families[i];
        info.queueCount = 1;
        info.pQueuePriorities = &priority;
        queueInfos.push_back(info);
    }
    std::vector<const char*> extensions = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkPhysicalDeviceRayQueryFeaturesKHR rq{};
    rq.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
    rq.rayQuery = VK_TRUE;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{};
    as.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    as.accelerationStructure = VK_TRUE;
    as.pNext = &rq;
    VkPhysicalDeviceVulkan12Features v12{};
    v12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    v12.bufferDeviceAddress = VK_TRUE;
    v12.pNext = &as;
    if (rayTracingSupported_) {
        extensions.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
        extensions.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
        extensions.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
    }
    VkDeviceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    if (rayTracingSupported_) info.pNext = &v12;
    info.queueCreateInfoCount = static_cast<std::uint32_t>(queueInfos.size());
    info.pQueueCreateInfos = queueInfos.data();
    info.enabledExtensionCount =
        static_cast<std::uint32_t>(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    check(vkCreateDevice(physicalDevice_, &info, nullptr, &device_),
          "vkCreateDevice");
    vkGetDeviceQueue(device_, graphicsFamily_, 0, &graphicsQueue_);
    vkGetDeviceQueue(device_, presentFamily_, 0, &presentQueue_);
    if (rayTracingSupported_) {
        auto load = [&](const char* name) {
            return vkGetDeviceProcAddr(device_, name);
        };
        vkCreateAccel_ = reinterpret_cast<PFN_vkCreateAccelerationStructureKHR>(
            load("vkCreateAccelerationStructureKHR"));
        vkDestroyAccel_ =
            reinterpret_cast<PFN_vkDestroyAccelerationStructureKHR>(
                load("vkDestroyAccelerationStructureKHR"));
        vkGetAccelBuildSizes_ =
            reinterpret_cast<PFN_vkGetAccelerationStructureBuildSizesKHR>(
                load("vkGetAccelerationStructureBuildSizesKHR"));
        vkCmdBuildAccel_ =
            reinterpret_cast<PFN_vkCmdBuildAccelerationStructuresKHR>(
                load("vkCmdBuildAccelerationStructuresKHR"));
        vkGetAccelAddress_ =
            reinterpret_cast<PFN_vkGetAccelerationStructureDeviceAddressKHR>(
                load("vkGetAccelerationStructureDeviceAddressKHR"));
        if (!vkCreateAccel_ || !vkDestroyAccel_ || !vkGetAccelBuildSizes_ ||
            !vkCmdBuildAccel_ || !vkGetAccelAddress_) {
            rayTracingSupported_ = false;  // honest fallback
        }
    }
}

std::uint32_t VulkanRenderer::findMemoryType(
    std::uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);
    for (std::uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) &&
            (memProps.memoryTypes[i].propertyFlags & properties) ==
                properties) {
            return i;
        }
    }
    throw std::runtime_error("Vulkan: no suitable memory type");
}

VulkanRenderer::Buffer VulkanRenderer::createBuffer(
    VkDeviceSize size, VkBufferUsageFlags usage,
    VkMemoryPropertyFlags properties) {
    Buffer buffer;
    buffer.size = size;
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = size;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    check(vkCreateBuffer(device_, &info, nullptr, &buffer.handle),
          "vkCreateBuffer");
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device_, buffer.handle, &req);
    VkMemoryAllocateFlagsInfo allocFlags{};
    allocFlags.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
    allocFlags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
        alloc.pNext = &allocFlags;
    }
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = findMemoryType(req.memoryTypeBits, properties);
    check(vkAllocateMemory(device_, &alloc, nullptr, &buffer.memory),
          "vkAllocateMemory");
    check(vkBindBufferMemory(device_, buffer.handle, buffer.memory, 0),
          "vkBindBufferMemory");
    if (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
        check(vkMapMemory(device_, buffer.memory, 0, size, 0,
                          &buffer.mapped),
              "vkMapMemory");
    }
    return buffer;
}

void VulkanRenderer::destroyBuffer(Buffer& buffer) {
    if (device_ == VK_NULL_HANDLE) return;
    if (buffer.mapped != nullptr) {
        vkUnmapMemory(device_, buffer.memory);
        buffer.mapped = nullptr;
    }
    if (buffer.handle != VK_NULL_HANDLE)
        vkDestroyBuffer(device_, buffer.handle, nullptr);
    if (buffer.memory != VK_NULL_HANDLE)
        vkFreeMemory(device_, buffer.memory, nullptr);
    buffer = Buffer{};
}

VulkanRenderer::Buffer VulkanRenderer::uploadGeometry(
    const void* data, VkDeviceSize size, VkBufferUsageFlags usage) {
    Buffer staging = createBuffer(
        size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging.mapped == nullptr || data == nullptr) {
        destroyBuffer(staging);
        throw std::runtime_error("geometry upload buffer is not mapped");
    }
    std::memcpy(staging.mapped, data, static_cast<std::size_t>(size));
    Buffer deviceBuffer;
    try {
        deviceBuffer = createBuffer(
            size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    } catch (...) {
        destroyBuffer(staging);
        throw;
    }

    VkCommandPool pool = VK_NULL_HANDLE;
    try {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = graphicsFamily_;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    check(vkCreateCommandPool(device_, &poolInfo, nullptr, &pool),
          "vkCreateCommandPool (upload)");
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = pool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    check(vkAllocateCommandBuffers(device_, &allocInfo, &cmd),
          "vkAllocateCommandBuffers (upload)");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");
    VkBufferCopy copy{};
    copy.size = size;
    vkCmdCopyBuffer(cmd, staging.handle, deviceBuffer.handle, 1, &copy);
    check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    check(vkQueueSubmit(graphicsQueue_, 1, &submit, VK_NULL_HANDLE),
          "vkQueueSubmit (upload)");
    check(vkQueueWaitIdle(graphicsQueue_), "vkQueueWaitIdle (upload)");
    } catch (...) {
        if (pool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_, pool, nullptr);
        }
        destroyBuffer(staging);
        destroyBuffer(deviceBuffer);
        throw;
    }
    vkDestroyCommandPool(device_, pool, nullptr);
    destroyBuffer(staging);
    return deviceBuffer;
}

void VulkanRenderer::destroySwapchain() {
    if (device_ == VK_NULL_HANDLE) return;
    for (VkFramebuffer fb : framebuffers_)
        vkDestroyFramebuffer(device_, fb, nullptr);
    framebuffers_.clear();
    for (VkImageView view : swapchainViews_)
        vkDestroyImageView(device_, view, nullptr);
    swapchainViews_.clear();
    swapchainImages_.clear();
    if (msaaColorView_ != VK_NULL_HANDLE)
        vkDestroyImageView(device_, msaaColorView_, nullptr);
    if (msaaColorImage_ != VK_NULL_HANDLE)
        vkDestroyImage(device_, msaaColorImage_, nullptr);
    if (msaaColorMemory_ != VK_NULL_HANDLE)
        vkFreeMemory(device_, msaaColorMemory_, nullptr);
    msaaColorView_ = VK_NULL_HANDLE;
    msaaColorImage_ = VK_NULL_HANDLE;
    msaaColorMemory_ = VK_NULL_HANDLE;
    if (depthView_ != VK_NULL_HANDLE)
        vkDestroyImageView(device_, depthView_, nullptr);
    if (depthImage_ != VK_NULL_HANDLE)
        vkDestroyImage(device_, depthImage_, nullptr);
    if (depthMemory_ != VK_NULL_HANDLE)
        vkFreeMemory(device_, depthMemory_, nullptr);
    depthView_ = VK_NULL_HANDLE;
    depthImage_ = VK_NULL_HANDLE;
    depthMemory_ = VK_NULL_HANDLE;
    if (swapchain_ != VK_NULL_HANDLE)
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
}

void VulkanRenderer::setMsaaSamples(int samples) {
    int clamped = 1;
    for (int n : {8, 4, 2, 1}) {
        if (samples >= n) { clamped = n; break; }
    }
    clamped = std::min(clamped, maxMsaaSamples_);
    if (clamped != requestedMsaaSamples_) {
        requestedMsaaSamples_ = clamped;
        swapchainDirty_ = true;
    }
}

int VulkanRenderer::msaaSamples() const {
    return static_cast<int>(sampleCount_);
}

void VulkanRenderer::createSwapchain() {
    sampleCount_ = static_cast<VkSampleCountFlagBits>(
        std::min(requestedMsaaSamples_, maxMsaaSamples_));
    VkSurfaceCapabilitiesKHR caps{};
    check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice_,
                                                    surface_, &caps),
          "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

    std::uint32_t formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_,
                                         &formatCount, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_,
                                         &formatCount, formats.data());
    VkSurfaceFormatKHR chosen = formats[0];
    for (const auto& f : formats) {
        if ((f.format == VK_FORMAT_B8G8R8A8_SRGB ||
             f.format == VK_FORMAT_R8G8B8A8_SRGB) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            chosen = f;
            break;
        }
    }
    swapchainFormat_ = chosen.format;

    std::uint32_t modeCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice_, surface_,
                                              &modeCount, nullptr);
    std::vector<VkPresentModeKHR> modes(modeCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice_, surface_,
                                              &modeCount, modes.data());
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
    for (VkPresentModeKHR m : modes) {
        if (m == VK_PRESENT_MODE_MAILBOX_KHR) presentMode = m;
    }

    if (caps.currentExtent.width !=
        std::numeric_limits<std::uint32_t>::max()) {
        extent_ = caps.currentExtent;
    } else {
        extent_.width = std::clamp(requestedWidth_, caps.minImageExtent.width,
                                   caps.maxImageExtent.width);
        extent_.height = std::clamp(requestedHeight_,
                                    caps.minImageExtent.height,
                                    caps.maxImageExtent.height);
    }

    std::uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0)
        imageCount = std::min(imageCount, caps.maxImageCount);

    captureSupported_ =
        (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (captureSupported_) usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    VkSwapchainCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    info.surface = surface_;
    info.minImageCount = imageCount;
    info.imageFormat = chosen.format;
    info.imageColorSpace = chosen.colorSpace;
    info.imageExtent = extent_;
    info.imageArrayLayers = 1;
    info.imageUsage = usage;
    const std::uint32_t familyIndices[2] = {graphicsFamily_, presentFamily_};
    if (graphicsFamily_ != presentFamily_) {
        info.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        info.queueFamilyIndexCount = 2;
        info.pQueueFamilyIndices = familyIndices;
    } else {
        info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }
    info.preTransform = caps.currentTransform;
    info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    info.presentMode = presentMode;
    info.clipped = VK_TRUE;
    check(vkCreateSwapchainKHR(device_, &info, nullptr, &swapchain_),
          "vkCreateSwapchainKHR");

    std::uint32_t actualCount = 0;
    vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount, nullptr);
    swapchainImages_.resize(actualCount);
    vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount,
                            swapchainImages_.data());
    swapchainViews_.resize(actualCount);
    for (std::uint32_t i = 0; i < actualCount; ++i) {
        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = swapchainImages_[i];
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = swapchainFormat_;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.layerCount = 1;
        check(vkCreateImageView(device_, &viewInfo, nullptr,
                                &swapchainViews_[i]),
              "vkCreateImageView");
    }

    // Depth image.
    depthFormat_ = VK_FORMAT_UNDEFINED;
    for (VkFormat candidate :
         {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT,
          VK_FORMAT_D24_UNORM_S8_UINT}) {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice_, candidate,
                                            &props);
        if (props.optimalTilingFeatures &
            VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
            depthFormat_ = candidate;
            break;
        }
    }
    if (depthFormat_ == VK_FORMAT_UNDEFINED) {
        throw std::runtime_error("Vulkan: no depth format supported");
    }
    VkImageCreateInfo depthInfo{};
    depthInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    depthInfo.imageType = VK_IMAGE_TYPE_2D;
    depthInfo.extent = {extent_.width, extent_.height, 1};
    depthInfo.mipLevels = 1;
    depthInfo.arrayLayers = 1;
    depthInfo.format = depthFormat_;
    depthInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    depthInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    depthInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    depthInfo.samples = sampleCount_;
    check(vkCreateImage(device_, &depthInfo, nullptr, &depthImage_),
          "vkCreateImage (depth)");
    VkMemoryRequirements depthReq{};
    vkGetImageMemoryRequirements(device_, depthImage_, &depthReq);
    VkMemoryAllocateInfo depthAlloc{};
    depthAlloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    depthAlloc.allocationSize = depthReq.size;
    depthAlloc.memoryTypeIndex = findMemoryType(
        depthReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    check(vkAllocateMemory(device_, &depthAlloc, nullptr, &depthMemory_),
          "vkAllocateMemory (depth)");
    check(vkBindImageMemory(device_, depthImage_, depthMemory_, 0),
          "vkBindImageMemory (depth)");
    VkImageViewCreateInfo depthViewInfo{};
    depthViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    depthViewInfo.image = depthImage_;
    depthViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    depthViewInfo.format = depthFormat_;
    depthViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    depthViewInfo.subresourceRange.levelCount = 1;
    depthViewInfo.subresourceRange.layerCount = 1;
    check(vkCreateImageView(device_, &depthViewInfo, nullptr, &depthView_),
          "vkCreateImageView (depth)");

    // Multisampled colour image (resolved into the swapchain).
    if (sampleCount_ != VK_SAMPLE_COUNT_1_BIT) {
        VkImageCreateInfo msaaInfo{};
        msaaInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        msaaInfo.imageType = VK_IMAGE_TYPE_2D;
        msaaInfo.extent = {extent_.width, extent_.height, 1};
        msaaInfo.mipLevels = 1;
        msaaInfo.arrayLayers = 1;
        msaaInfo.format = swapchainFormat_;
        msaaInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        msaaInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        msaaInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        msaaInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        msaaInfo.samples = sampleCount_;
        check(vkCreateImage(device_, &msaaInfo, nullptr, &msaaColorImage_),
              "vkCreateImage (MSAA colour)");
        VkMemoryRequirements msaaReq{};
        vkGetImageMemoryRequirements(device_, msaaColorImage_, &msaaReq);
        VkMemoryAllocateInfo msaaAlloc{};
        msaaAlloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        msaaAlloc.allocationSize = msaaReq.size;
        msaaAlloc.memoryTypeIndex = findMemoryType(
            msaaReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkAllocateMemory(device_, &msaaAlloc, nullptr,
                               &msaaColorMemory_),
              "vkAllocateMemory (MSAA colour)");
        check(vkBindImageMemory(device_, msaaColorImage_, msaaColorMemory_, 0),
              "vkBindImageMemory (MSAA colour)");
        VkImageViewCreateInfo msaaViewInfo{};
        msaaViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        msaaViewInfo.image = msaaColorImage_;
        msaaViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        msaaViewInfo.format = swapchainFormat_;
        msaaViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        msaaViewInfo.subresourceRange.levelCount = 1;
        msaaViewInfo.subresourceRange.layerCount = 1;
        check(vkCreateImageView(device_, &msaaViewInfo, nullptr,
                                &msaaColorView_),
              "vkCreateImageView (MSAA colour)");
    }

    // Render pass (needs the swapchain + depth formats).
    if (renderPass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device_, renderPass_, nullptr);
        renderPass_ = VK_NULL_HANDLE;
    }
    const bool msaa = sampleCount_ != VK_SAMPLE_COUNT_1_BIT;
    VkAttachmentDescription attachments[3]{};
    attachments[0].format = swapchainFormat_;
    attachments[0].samples = sampleCount_;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE
                                  : VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[1].format = depthFormat_;
    attachments[1].samples = sampleCount_;
    attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[1].finalLayout =
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depthRef{
        1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkAttachmentReference resolveRef{
        2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    if (msaa) {
        attachments[2].format = swapchainFormat_;
        attachments[2].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[2].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[2].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[2].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[2].finalLayout =
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    if (msaa) subpass.pResolveAttachments = &resolveRef;
    subpass.pDepthStencilAttachment = &depthRef;
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask =
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstStageMask =
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo passInfo{};
    passInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    passInfo.attachmentCount = msaa ? 3 : 2;
    passInfo.pAttachments = attachments;
    passInfo.subpassCount = 1;
    passInfo.pSubpasses = &subpass;
    passInfo.dependencyCount = 1;
    passInfo.pDependencies = &dependency;
    check(vkCreateRenderPass(device_, &passInfo, nullptr, &renderPass_),
          "vkCreateRenderPass");

    framebuffers_.resize(actualCount);
    for (std::uint32_t i = 0; i < actualCount; ++i) {
        VkImageView fbAttachments[3] = {
            msaa ? msaaColorView_ : swapchainViews_[i], depthView_,
            swapchainViews_[i]};
        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = renderPass_;
        fbInfo.attachmentCount = msaa ? 3 : 2;
        fbInfo.pAttachments = fbAttachments;
        fbInfo.width = extent_.width;
        fbInfo.height = extent_.height;
        fbInfo.layers = 1;
        check(vkCreateFramebuffer(device_, &fbInfo, nullptr,
                                  &framebuffers_[i]),
              "vkCreateFramebuffer");
    }

    // Preallocate the capture buffer here, not on the capture
    // frame: allocating/mapping host memory mid-stream while
    // ray-tracing resources are live segfaults Mesa lavapipe in
    // vkCmdBuildAccelerationStructuresKHR (observed 2026-12-15).
    {
        const VkDeviceSize needed =
            static_cast<VkDeviceSize>(extent_.width) * extent_.height * 4;
        if (captureBuffer_.size < needed) {
            destroyBuffer(captureBuffer_);
            captureBuffer_ = createBuffer(
                needed, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
    }

    // Pipelines depend on the render pass; rebuild them with it.
    createPipelines();
    imagesInFlight_.assign(actualCount, VK_NULL_HANDLE);
    swapchainDirty_ = false;
}

void VulkanRenderer::recreateSwapchain() {
    vkDeviceWaitIdle(device_);
    destroySyncObjects();
    destroySwapchain();
    createSwapchain();
    createSyncObjects();
}

void VulkanRenderer::resize(std::uint32_t width, std::uint32_t height) {
    if (width != requestedWidth_ || height != requestedHeight_) {
        requestedWidth_ = width;
        requestedHeight_ = height;
        swapchainDirty_ = true;
    }
}

void VulkanRenderer::createDescriptorSetLayout() {
    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    binding.descriptorCount = 1;
    binding.stageFlags =
        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = 1;
    info.pBindings = &binding;
    check(vkCreateDescriptorSetLayout(device_, &info, nullptr,
                                      &descriptorLayout_),
          "vkCreateDescriptorSetLayout");
}

VkShaderModule VulkanRenderer::createShaderModule(const std::uint32_t* code,
                                                  std::size_t sizeBytes) {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = sizeBytes;
    info.pCode = code;
    VkShaderModule shaderModule = VK_NULL_HANDLE;
    check(vkCreateShaderModule(device_, &info, nullptr, &shaderModule),
          "vkCreateShaderModule");
    return shaderModule;
}

void VulkanRenderer::createPipelines() {
    if (renderPass_ == VK_NULL_HANDLE) return;  // built with swapchain
    for (VkPipeline* p : {&bodyPipeline_, &bodyRtPipeline_, &ringPipeline_,
                          &trailPipeline_, &starPipeline_}) {
        if (*p != VK_NULL_HANDLE) {
            vkDestroyPipeline(device_, *p, nullptr);
            *p = VK_NULL_HANDLE;
        }
    }
    if (pipelineLayout_ == VK_NULL_HANDLE) {
        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pushRange.offset = 0;
        pushRange.size = sizeof(PushConstants);
        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &descriptorLayout_;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pushRange;
        check(vkCreatePipelineLayout(device_, &layoutInfo, nullptr,
                                     &pipelineLayout_),
              "vkCreatePipelineLayout");
        VkPipelineLayoutCreateInfo trailLayoutInfo{};
        trailLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        trailLayoutInfo.setLayoutCount = 1;
        trailLayoutInfo.pSetLayouts = &descriptorLayout_;
        check(vkCreatePipelineLayout(device_, &trailLayoutInfo, nullptr,
                                     &trailPipelineLayout_),
              "vkCreatePipelineLayout (trail)");
        if (rayTracingSupported_) {
            VkPipelineLayoutCreateInfo rtLayoutInfo{};
            rtLayoutInfo.sType =
                VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            rtLayoutInfo.setLayoutCount = 1;
            rtLayoutInfo.pSetLayouts = &rtDescriptorLayout_;
            rtLayoutInfo.pushConstantRangeCount = 1;
            rtLayoutInfo.pPushConstantRanges = &pushRange;
            check(vkCreatePipelineLayout(device_, &rtLayoutInfo, nullptr,
                                         &bodyRtPipelineLayout_),
                  "vkCreatePipelineLayout (ray tracing)");
        }
    }

    VkShaderModule bodyVert =
        createShaderModule(shaders::body_vert, shaders::body_vert_size);
    VkShaderModule bodyFrag =
        createShaderModule(shaders::body_frag, shaders::body_frag_size);
    VkShaderModule trailVert =
        createShaderModule(shaders::trail_vert, shaders::trail_vert_size);
    VkShaderModule trailFrag =
        createShaderModule(shaders::trail_frag, shaders::trail_frag_size);
    VkShaderModule bodyRtFrag = VK_NULL_HANDLE;
    if (rayTracingSupported_) {
        bodyRtFrag = createShaderModule(shaders::body_rt_frag,
                                        shaders::body_rt_frag_size);
    }

    auto stage = [](VkShaderStageFlagBits stageBit, VkShaderModule shader) {
        VkPipelineShaderStageCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage = stageBit;
        info.module = shader;
        info.pName = "main";
        return info;
    };

    // Vertex input for bodies/rings: position + normal.
    VkVertexInputBindingDescription bodyBinding{};
    bodyBinding.binding = 0;
    bodyBinding.stride = sizeof(Vertex);
    bodyBinding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription bodyAttrs[2]{};
    bodyAttrs[0].location = 0;
    bodyAttrs[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    bodyAttrs[0].offset = offsetof(Vertex, position);
    bodyAttrs[1].location = 1;
    bodyAttrs[1].format = VK_FORMAT_R32G32B32_SFLOAT;
    bodyAttrs[1].offset = offsetof(Vertex, normal);
    VkPipelineVertexInputStateCreateInfo bodyVertexInput{};
    bodyVertexInput.sType =
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    bodyVertexInput.vertexBindingDescriptionCount = 1;
    bodyVertexInput.pVertexBindingDescriptions = &bodyBinding;
    bodyVertexInput.vertexAttributeDescriptionCount = 2;
    bodyVertexInput.pVertexAttributeDescriptions = bodyAttrs;

    // Vertex input for trails: position + colour.
    VkVertexInputBindingDescription trailBinding{};
    trailBinding.binding = 0;
    trailBinding.stride = sizeof(TrailVertex);
    trailBinding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription trailAttrs[2]{};
    trailAttrs[0].location = 0;
    trailAttrs[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    trailAttrs[0].offset = offsetof(TrailVertex, position);
    trailAttrs[1].location = 1;
    trailAttrs[1].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    trailAttrs[1].offset = offsetof(TrailVertex, color);
    VkPipelineVertexInputStateCreateInfo trailVertexInput{};
    trailVertexInput.sType =
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    trailVertexInput.vertexBindingDescriptionCount = 1;
    trailVertexInput.pVertexBindingDescriptions = &trailBinding;
    trailVertexInput.vertexAttributeDescriptionCount = 2;
    trailVertexInput.pVertexAttributeDescriptions = trailAttrs;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                      VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = sampleCount_;

    auto makePipeline = [&](VkShaderModule vert, VkShaderModule frag,
                            const VkPipelineVertexInputStateCreateInfo& vi,
                            VkPrimitiveTopology topology, VkCullModeFlags cull,
                            bool blend, bool depthWrite,
                            VkPipelineLayout layout) {
        VkPipelineShaderStageCreateInfo stages[2] = {
            stage(VK_SHADER_STAGE_VERTEX_BIT, vert),
            stage(VK_SHADER_STAGE_FRAGMENT_BIT, frag)};
        VkPipelineInputAssemblyStateCreateInfo assembly{};
        assembly.sType =
            VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        assembly.topology = topology;
        VkPipelineRasterizationStateCreateInfo raster{};
        raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = cull;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.0f;
        VkPipelineDepthStencilStateCreateInfo depth{};
        depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS;
        VkPipelineColorBlendAttachmentState blendAttachment{};
        blendAttachment.colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        blendAttachment.blendEnable = blend ? VK_TRUE : VK_FALSE;
        blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        blendAttachment.dstColorBlendFactor =
            VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
        blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstAlphaBlendFactor =
            VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
        VkPipelineColorBlendStateCreateInfo blending{};
        blending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        blending.attachmentCount = 1;
        blending.pAttachments = &blendAttachment;

        VkGraphicsPipelineCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &vi;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewportState;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &multisample;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &blending;
        info.pDynamicState = &dynamicState;
        info.layout = layout;
        info.renderPass = renderPass_;
        info.subpass = 0;
        VkPipeline pipeline = VK_NULL_HANDLE;
        check(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &info,
                                        nullptr, &pipeline),
              "vkCreateGraphicsPipelines");
        return pipeline;
    };

    bodyPipeline_ = makePipeline(bodyVert, bodyFrag, bodyVertexInput,
                                 VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                                 VK_CULL_MODE_BACK_BIT, false, true,
                                 pipelineLayout_);
    if (rayTracingSupported_) {
        bodyRtPipeline_ = makePipeline(bodyVert, bodyRtFrag, bodyVertexInput,
                                       VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                                       VK_CULL_MODE_BACK_BIT, false, true,
                                       bodyRtPipelineLayout_);
    }
    ringPipeline_ = makePipeline(bodyVert, bodyFrag, bodyVertexInput,
                                 VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                                 VK_CULL_MODE_NONE, true, false,
                                 pipelineLayout_);
    trailPipeline_ = makePipeline(trailVert, trailFrag, trailVertexInput,
                                  VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,
                                  VK_CULL_MODE_NONE, true, false,
                                  trailPipelineLayout_);
    starPipeline_ = makePipeline(trailVert, trailFrag, trailVertexInput,
                                 VK_PRIMITIVE_TOPOLOGY_POINT_LIST,
                                 VK_CULL_MODE_NONE, true, false,
                                 trailPipelineLayout_);

    vkDestroyShaderModule(device_, bodyVert, nullptr);
    vkDestroyShaderModule(device_, bodyFrag, nullptr);
    vkDestroyShaderModule(device_, trailVert, nullptr);
    vkDestroyShaderModule(device_, trailFrag, nullptr);
    if (bodyRtFrag != VK_NULL_HANDLE)
        vkDestroyShaderModule(device_, bodyRtFrag, nullptr);
}

void VulkanRenderer::createGeometry() {
    // Unit sphere, latitude/longitude grid.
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
            const std::uint32_t a = lat * (kLonBands + 1) + lon;
            const std::uint32_t b = a + kLonBands + 1;
            indices.insert(indices.end(), {a, a + 1, b, b, a + 1, b + 1});
        }
    }
    sphereIndexCount_ = static_cast<std::uint32_t>(indices.size());
    sphereVertices_ = uploadGeometry(
        vertices.data(), vertices.size() * sizeof(Vertex),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    sphereIndices_ = uploadGeometry(
        indices.data(), indices.size() * sizeof(std::uint32_t),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT);

    // Ring annulus in the XZ plane, inner radius 1.4 and outer 2.3
    // in units of the body's visual radius, normal +Y.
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
    ringIndexCount_ = static_cast<std::uint32_t>(ringIdx.size());
    ringVertices_ = uploadGeometry(ringVerts.data(),
                                   ringVerts.size() * sizeof(Vertex),
                                   VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    ringIndices_ = uploadGeometry(ringIdx.data(),
                                  ringIdx.size() * sizeof(std::uint32_t),
                                  VK_BUFFER_USAGE_INDEX_BUFFER_BIT);

    // Deterministic background starfield on a 120 AU sphere
    // (display only; not to any physical scale).
    {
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
        starVertexCount_ = static_cast<std::uint32_t>(stars.size());
        starVertices_ = uploadGeometry(stars.data(),
                                       stars.size() * sizeof(TrailVertex),
                                       VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }

    trailCapacityVertices_ = 16384;
    trailVertices_ = createBuffer(
        trailCapacityVertices_ * sizeof(TrailVertex),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
}

void VulkanRenderer::createUniformBuffers() {
    uniformBuffers_.resize(kFramesInFlight);
    for (Buffer& b : uniformBuffers_) {
        b = createBuffer(sizeof(UniformBufferObject),
                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
}

void VulkanRenderer::createDescriptorPoolAndSets() {
    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSize.descriptorCount = kFramesInFlight;
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    poolInfo.maxSets = kFramesInFlight;
    check(vkCreateDescriptorPool(device_, &poolInfo, nullptr,
                                 &descriptorPool_),
          "vkCreateDescriptorPool");

    std::vector<VkDescriptorSetLayout> layouts(kFramesInFlight,
                                               descriptorLayout_);
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = descriptorPool_;
    allocInfo.descriptorSetCount = kFramesInFlight;
    allocInfo.pSetLayouts = layouts.data();
    descriptorSets_.resize(kFramesInFlight);
    check(vkAllocateDescriptorSets(device_, &allocInfo,
                                   descriptorSets_.data()),
          "vkAllocateDescriptorSets");

    for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = uniformBuffers_[i].handle;
        bufferInfo.offset = 0;
        bufferInfo.range = sizeof(UniformBufferObject);
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = descriptorSets_[i];
        write.dstBinding = 0;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.descriptorCount = 1;
        write.pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    }
}

void VulkanRenderer::createCommandPoolAndBuffers() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = graphicsFamily_;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    check(vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_),
          "vkCreateCommandPool");
    commandBuffers_.resize(kFramesInFlight);
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = kFramesInFlight;
    check(vkAllocateCommandBuffers(device_, &allocInfo,
                                   commandBuffers_.data()),
          "vkAllocateCommandBuffers");
}

void VulkanRenderer::createSyncObjects() {
    destroySyncObjects();
    imageAvailable_.resize(kFramesInFlight);
    inFlightFences_.resize(kFramesInFlight);
    renderFinished_.resize(swapchainImages_.size());
    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
        check(vkCreateSemaphore(device_, &semInfo, nullptr,
                                &imageAvailable_[i]),
              "vkCreateSemaphore");
        check(vkCreateFence(device_, &fenceInfo, nullptr,
                            &inFlightFences_[i]),
              "vkCreateFence");
    }
    for (VkSemaphore& sem : renderFinished_) {
        check(vkCreateSemaphore(device_, &semInfo, nullptr, &sem),
              "vkCreateSemaphore");
    }
    currentFrame_ = 0;
}

void VulkanRenderer::destroySyncObjects() {
    if (device_ == VK_NULL_HANDLE) return;
    for (VkSemaphore s : imageAvailable_)
        if (s != VK_NULL_HANDLE) vkDestroySemaphore(device_, s, nullptr);
    for (VkSemaphore s : renderFinished_)
        if (s != VK_NULL_HANDLE) vkDestroySemaphore(device_, s, nullptr);
    for (VkFence f : inFlightFences_)
        if (f != VK_NULL_HANDLE) vkDestroyFence(device_, f, nullptr);
    imageAvailable_.clear();
    renderFinished_.clear();
    inFlightFences_.clear();
    imagesInFlight_.clear();
}

void VulkanRenderer::recordCommandBuffer(
    VkCommandBuffer cmd, std::uint32_t imageIndex, const Camera& camera,
    const std::vector<RenderBody>& bodies,
    const std::vector<RenderTrail>& trails, const Vector3D& lightPosAu,
    bool capture) {
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    check(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");

    if (rayTracingEnabled()) {
        buildTopLevelAccelerationStructure(cmd, bodies);
        VkMemoryBarrier asBarrier{};
        asBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        asBarrier.srcAccessMask =
            VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        asBarrier.dstAccessMask =
            VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        vkCmdPipelineBarrier(
            cmd, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &asBarrier, 0,
            nullptr, 0, nullptr);
    }

    VkClearValue clears[3]{};
    clears[0].color = {{0.008f, 0.010f, 0.022f, 1.0f}};  // deep space
    clears[1].depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo passBegin{};
    passBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    passBegin.renderPass = renderPass_;
    passBegin.framebuffer = framebuffers_[imageIndex];
    passBegin.renderArea = {{0, 0}, extent_};
    passBegin.clearValueCount =
        sampleCount_ != VK_SAMPLE_COUNT_1_BIT ? 3 : 2;
    passBegin.pClearValues = clears;
    vkCmdBeginRenderPass(cmd, &passBegin, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{};
    viewport.width = static_cast<float>(extent_.width);
    viewport.height = static_cast<float>(extent_.height);
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{{0, 0}, extent_};
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    // Background stars, then orbit trails (depth-tested, no
    // depth write), then opaque bodies, then transparent rings.
    if (starVertexCount_ > 0) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, starPipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                trailPipelineLayout_, 0, 1,
                                &descriptorSets_[currentFrame_], 0, nullptr);
        VkDeviceSize starOffset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &starVertices_.handle, &starOffset);
        vkCmdDraw(cmd, starVertexCount_, 1, 0, 0);
    }

    std::size_t totalTrailVertices = 0;
    for (const RenderTrail& t : trails) totalTrailVertices += t.pointsAu.size();
    if (totalTrailVertices > trailCapacityVertices_) {
        // Grow the dynamic buffer. Safe here: drawFrame waited on
        // this frame's fence, and recreation waits for device idle.
        vkDeviceWaitIdle(device_);
        destroyBuffer(trailVertices_);
        trailCapacityVertices_ = totalTrailVertices * 2;
        trailVertices_ = createBuffer(
            trailCapacityVertices_ * sizeof(TrailVertex),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    if (totalTrailVertices > 0) {
        auto* dst = static_cast<TrailVertex*>(trailVertices_.mapped);
        if (dst == nullptr) {
            throw std::runtime_error("trail buffer is not mapped");
        }
        std::vector<std::pair<std::uint32_t, std::uint32_t>> draws;
        std::uint32_t offset = 0;
        for (const RenderTrail& trail : trails) {
            const std::size_t n = trail.pointsAu.size();
            for (std::size_t i = 0; i < n; ++i) {
                const Vector3D& p = trail.pointsAu[i];
                // Alpha ramps from faint (oldest) to solid (newest).
                const float fade =
                    n > 1 ? static_cast<float>(i) / static_cast<float>(n - 1)
                          : 1.0f;
                dst[offset + i] = {{static_cast<float>(p.x),
                                    static_cast<float>(p.y),
                                    static_cast<float>(p.z)},
                                   {static_cast<float>(trail.color.x),
                                    static_cast<float>(trail.color.y),
                                    static_cast<float>(trail.color.z),
                                    0.08f + 0.55f * fade}};
            }
            if (n >= 2) draws.emplace_back(offset, static_cast<std::uint32_t>(n));
            offset += static_cast<std::uint32_t>(n);
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, trailPipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                trailPipelineLayout_, 0, 1,
                                &descriptorSets_[currentFrame_], 0, nullptr);
        VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &trailVertices_.handle, &zero);
        for (const auto& [first, count] : draws) {
            vkCmdDraw(cmd, count, 1, first, 0);
        }
    }

    // Bodies, then rings (transparent, after opaque).
    const bool useRt = rayTracingEnabled();
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      useRt ? bodyRtPipeline_ : bodyPipeline_);
    vkCmdBindDescriptorSets(
        cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
        useRt ? bodyRtPipelineLayout_ : pipelineLayout_, 0, 1,
        useRt ? &rtDescriptorSets_[currentFrame_]
              : &descriptorSets_[currentFrame_],
        0, nullptr);
    VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &sphereVertices_.handle, &zero);
    vkCmdBindIndexBuffer(cmd, sphereIndices_.handle, 0, VK_INDEX_TYPE_UINT32);
    std::size_t bodyIndex = 0;
    for (const RenderBody& body : bodies) {
        const Matrix4x4 model =
            Matrix4x4::translation(body.scenePosAu) *
            Matrix4x4::scale(body.visualRadiusAu);
        PushConstants push{};
        const auto modelFloats = model.toFloatArray();
        std::memcpy(push.model, modelFloats.data(), sizeof(push.model));
        push.color[0] = static_cast<float>(body.color.x);
        push.color[1] = static_cast<float>(body.color.y);
        push.color[2] = static_cast<float>(body.color.z);
        push.color[3] = 1.0f;
        push.params[0] = body.emissive ? 1.0f : 0.0f;
        push.params[1] = 0.0f;
        push.params[2] = static_cast<float>(bodyIndex++);
        push.params[3] = static_cast<float>(body.visualRadiusAu);
        vkCmdPushConstants(cmd,
                           useRt ? bodyRtPipelineLayout_ : pipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push),
                           &push);
        vkCmdDrawIndexed(cmd, sphereIndexCount_, 1, 0, 0, 0);
    }

    bool anyRings = false;
    for (const RenderBody& body : bodies) anyRings = anyRings || body.hasRings;
    if (anyRings) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ringPipeline_);
        vkCmdBindVertexBuffers(cmd, 0, 1, &ringVertices_.handle, &zero);
        vkCmdBindIndexBuffer(cmd, ringIndices_.handle, 0,
                             VK_INDEX_TYPE_UINT32);
        for (const RenderBody& body : bodies) {
            if (!body.hasRings) continue;
            const double tilt = body.ringTiltDegrees * kPi / 180.0;
            const Matrix4x4 model =
                Matrix4x4::translation(body.scenePosAu) *
                Matrix4x4::rotationX(tilt) *
                Matrix4x4::scale(body.visualRadiusAu);
            PushConstants push{};
            const auto modelFloats = model.toFloatArray();
            std::memcpy(push.model, modelFloats.data(), sizeof(push.model));
            push.color[0] = static_cast<float>(body.color.x);
            push.color[1] = static_cast<float>(body.color.y);
            push.color[2] = static_cast<float>(body.color.z);
            push.color[3] = static_cast<float>(body.ringOpacity);
            push.params[0] = 0.0f;
            push.params[1] = 1.0f;
            vkCmdPushConstants(cmd, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push),
                               &push);
            vkCmdDrawIndexed(cmd, ringIndexCount_, 1, 0, 0, 0);
        }
    }

    vkCmdEndRenderPass(cmd);

    // Transition the colour image for presentation (via transfer
    // source first when capturing this frame).
    auto barrier = [&](VkImageLayout from, VkImageLayout to,
                       VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                       VkPipelineStageFlags srcStage,
                       VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = swapchainImages_[imageIndex];
        b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        b.subresourceRange.levelCount = 1;
        b.subresourceRange.layerCount = 1;
        b.srcAccessMask = srcAccess;
        b.dstAccessMask = dstAccess;
        vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0,
                             nullptr, 1, &b);
    };

    if (capture) {
        barrier(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = {extent_.width, extent_.height, 1};
        vkCmdCopyImageToBuffer(cmd, swapchainImages_[imageIndex],
                               VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               captureBuffer_.handle, 1, &region);
        barrier(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_ACCESS_TRANSFER_READ_BIT, 0,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    } else {
        barrier(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    }

    check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    (void)camera;
    (void)lightPosAu;
}

bool VulkanRenderer::drawFrame(const Camera& camera,
                               const std::vector<RenderBody>& bodies,
                               const std::vector<RenderTrail>& trails,
                               const Vector3D& lightPosAu,
                               CaptureFrame* captureFrame) {
    if (requestedWidth_ == 0 || requestedHeight_ == 0) return false;
    if (swapchainDirty_ || swapchain_ == VK_NULL_HANDLE) {
        recreateSwapchain();
    }
    const bool capture = captureFrame != nullptr;
    if (capture && !captureSupported_) {
        throw std::runtime_error(
            "Vulkan: swapchain does not support TRANSFER_SRC capture");
    }
    check(vkWaitForFences(device_, 1, &inFlightFences_[currentFrame_],
                          VK_TRUE, std::numeric_limits<std::uint64_t>::max()),
          "vkWaitForFences");

    std::uint32_t imageIndex = 0;
    VkResult acquire = vkAcquireNextImageKHR(
        device_, swapchain_, std::numeric_limits<std::uint64_t>::max(),
        imageAvailable_[currentFrame_], VK_NULL_HANDLE, &imageIndex);
    if (acquire == VK_ERROR_OUT_OF_DATE_KHR) {
        swapchainDirty_ = true;
        return false;
    }
    if (acquire != VK_SUCCESS && acquire != VK_SUBOPTIMAL_KHR) {
        fail("vkAcquireNextImageKHR", acquire);
    }

    if (imagesInFlight_[imageIndex] != VK_NULL_HANDLE) {
        check(vkWaitForFences(device_, 1, &imagesInFlight_[imageIndex],
                              VK_TRUE,
                              std::numeric_limits<std::uint64_t>::max()),
              "vkWaitForFences (image)");
    }
    imagesInFlight_[imageIndex] = inFlightFences_[currentFrame_];

    // Update this frame's uniform buffer.
    UniformBufferObject ubo{};
    const auto vp = camera.viewProjectionMatrix().toFloatArray();
    std::memcpy(ubo.viewProj, vp.data(), sizeof(ubo.viewProj));
    const Vector3D camPos = camera.positionAu();
    ubo.cameraPos[0] = static_cast<float>(camPos.x);
    ubo.cameraPos[1] = static_cast<float>(camPos.y);
    ubo.cameraPos[2] = static_cast<float>(camPos.z);
    ubo.cameraPos[3] = 1.0f;
    ubo.lightPos[0] = static_cast<float>(lightPosAu.x);
    ubo.lightPos[1] = static_cast<float>(lightPosAu.y);
    ubo.lightPos[2] = static_cast<float>(lightPosAu.z);
    ubo.lightPos[3] =
        bodies.empty() ? 0.0f
                       : static_cast<float>(bodies.front().visualRadiusAu);
    if (uniformBuffers_[currentFrame_].mapped == nullptr) {
        throw std::runtime_error("uniform buffer is not mapped");
    }
    std::memcpy(uniformBuffers_[currentFrame_].mapped, &ubo, sizeof(ubo));

    VkCommandBuffer cmd = commandBuffers_[currentFrame_];
    check(vkResetCommandBuffer(cmd, 0), "vkResetCommandBuffer");
    recordCommandBuffer(cmd, imageIndex, camera, bodies, trails, lightPosAu,
                        capture);

    check(vkResetFences(device_, 1, &inFlightFences_[currentFrame_]),
          "vkResetFences");
    VkPipelineStageFlags waitStage =
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &imageAvailable_[currentFrame_];
    submit.pWaitDstStageMask = &waitStage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &renderFinished_[imageIndex];
    check(vkQueueSubmit(graphicsQueue_, 1, &submit,
                        inFlightFences_[currentFrame_]),
          "vkQueueSubmit");

    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &renderFinished_[imageIndex];
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain_;
    present.pImageIndices = &imageIndex;
    VkResult presentResult = vkQueuePresentKHR(presentQueue_, &present);
    if (presentResult == VK_ERROR_OUT_OF_DATE_KHR ||
        presentResult == VK_SUBOPTIMAL_KHR || swapchainDirty_) {
        swapchainDirty_ = true;
    } else if (presentResult != VK_SUCCESS) {
        fail("vkQueuePresentKHR", presentResult);
    }

    if (capture) {
        check(vkWaitForFences(device_, 1, &inFlightFences_[currentFrame_],
                              VK_TRUE,
                              std::numeric_limits<std::uint64_t>::max()),
              "vkWaitForFences (capture)");
        readCapturePixels(*captureFrame);
    }

    currentFrame_ = (currentFrame_ + 1) % kFramesInFlight;
    return true;
}

void VulkanRenderer::readCapturePixels(CaptureFrame& capture) {
    capture.width = extent_.width;
    capture.height = extent_.height;
    capture.rgba.resize(static_cast<std::size_t>(extent_.width) *
                        extent_.height * 4);
    if (captureBuffer_.mapped == nullptr) {
        throw std::runtime_error("capture buffer is not mapped");
    }
    const auto* pixels =
        static_cast<const std::uint8_t*>(captureBuffer_.mapped);
    const bool bgra = (swapchainFormat_ == VK_FORMAT_B8G8R8A8_SRGB ||
                       swapchainFormat_ == VK_FORMAT_B8G8R8A8_UNORM);
    for (std::size_t i = 0; i < capture.rgba.size() / 4; ++i) {
        const std::uint8_t* src = pixels + i * 4;
        std::uint8_t* dst = capture.rgba.data() + i * 4;
        dst[0] = bgra ? src[2] : src[0];
        dst[1] = src[1];
        dst[2] = bgra ? src[0] : src[2];
        dst[3] = 255;
    }
}

// ------------------------------------------------------------------
// Ray tracing: one unit-sphere BLAS, instanced per body in a TLAS
// rebuilt each frame (71 instances; trivial cost). The body
// fragment shader (shaders/body_rt.frag) traces a shadow ray to
// the Sun. Only created when rayTracingSupported_.

VkDeviceAddress VulkanRenderer::bufferDeviceAddress(VkBuffer buffer) {
    VkBufferDeviceAddressInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    info.buffer = buffer;
    return vkGetBufferDeviceAddress(device_, &info);
}

namespace {
// Run `record` in a one-time command buffer and wait for it.
template <typename F>
void oneTimeSubmit(VkDevice device, VkQueue queue,
                   std::uint32_t queueFamily, F&& record) {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = queueFamily;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    check(vkCreateCommandPool(device, &poolInfo, nullptr, &pool),
          "vkCreateCommandPool (one-time)");
    struct PoolGuard {
        VkDevice device;
        VkCommandPool pool;
        ~PoolGuard() { vkDestroyCommandPool(device, pool, nullptr); }
    } poolGuard{device, pool};
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.commandPool = pool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    check(vkAllocateCommandBuffers(device, &alloc, &cmd),
          "vkAllocateCommandBuffers (one-time)");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");
    record(cmd);
    check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    check(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE),
          "vkQueueSubmit (one-time)");
    check(vkQueueWaitIdle(queue), "vkQueueWaitIdle (one-time)");
}
}  // namespace

void VulkanRenderer::createRayTracingResources() {
    // Descriptor layout: binding 0 uniform buffer (shared with the
    // raster path), binding 1 top-level acceleration structure.
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags =
        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType =
        VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 2;
    layoutInfo.pBindings = bindings;
    check(vkCreateDescriptorSetLayout(device_, &layoutInfo, nullptr,
                                      &rtDescriptorLayout_),
          "vkCreateDescriptorSetLayout (ray tracing)");

    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = kFramesInFlight;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    poolSizes[1].descriptorCount = kFramesInFlight;
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = poolSizes;
    poolInfo.maxSets = kFramesInFlight;
    check(vkCreateDescriptorPool(device_, &poolInfo, nullptr,
                                 &rtDescriptorPool_),
          "vkCreateDescriptorPool (ray tracing)");
    std::vector<VkDescriptorSetLayout> layouts(kFramesInFlight,
                                               rtDescriptorLayout_);
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = rtDescriptorPool_;
    allocInfo.descriptorSetCount = kFramesInFlight;
    allocInfo.pSetLayouts = layouts.data();
    rtDescriptorSets_.resize(kFramesInFlight);
    check(vkAllocateDescriptorSets(device_, &allocInfo,
                                   rtDescriptorSets_.data()),
          "vkAllocateDescriptorSets (ray tracing)");

    // Low-poly unit sphere for the BLAS (shadow silhouettes do not
    // need the render mesh's tessellation).
    constexpr int kLat = 16, kLon = 24;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    for (int lat = 0; lat <= kLat; ++lat) {
        const double theta = kPi * lat / kLat;
        for (int lon = 0; lon <= kLon; ++lon) {
            const double phi = 2.0 * kPi * lon / kLon;
            const float x = static_cast<float>(std::sin(theta) * std::cos(phi));
            const float y = static_cast<float>(std::cos(theta));
            const float z = static_cast<float>(std::sin(theta) * std::sin(phi));
            vertices.push_back({{x, y, z}, {x, y, z}});
        }
    }
    for (int lat = 0; lat < kLat; ++lat) {
        for (int lon = 0; lon < kLon; ++lon) {
            const std::uint32_t a = lat * (kLon + 1) + lon;
            const std::uint32_t b = a + kLon + 1;
            indices.insert(indices.end(), {a, a + 1, b, b, a + 1, b + 1});
        }
    }
    rtSphereIndexCount_ = static_cast<std::uint32_t>(indices.size());
    const VkBufferUsageFlags asInput =
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
        VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    rtSphereVertices_ = uploadGeometry(
        vertices.data(), vertices.size() * sizeof(Vertex), asInput);
    rtSphereIndices_ = uploadGeometry(
        indices.data(), indices.size() * sizeof(std::uint32_t), asInput);

    // BLAS build.
    VkAccelerationStructureGeometryTrianglesDataKHR triangles{};
    triangles.sType =
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    triangles.vertexData.deviceAddress =
        bufferDeviceAddress(rtSphereVertices_.handle);
    triangles.vertexStride = sizeof(Vertex);
    triangles.maxVertex = static_cast<std::uint32_t>(vertices.size() - 1);
    triangles.indexType = VK_INDEX_TYPE_UINT32;
    triangles.indexData.deviceAddress =
        bufferDeviceAddress(rtSphereIndices_.handle);
    VkAccelerationStructureGeometryKHR geometry{};
    geometry.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    geometry.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    geometry.geometry.triangles = triangles;
    geometry.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    const std::uint32_t primitiveCount = rtSphereIndexCount_ / 3;
    VkAccelerationStructureBuildGeometryInfoKHR buildInfo{};
    buildInfo.sType =
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    buildInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    buildInfo.flags =
        VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR |
        VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR;
    buildInfo.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    buildInfo.geometryCount = 1;
    buildInfo.pGeometries = &geometry;
    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    sizes.sType =
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    vkGetAccelBuildSizes_(device_,
                          VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                          &buildInfo, &primitiveCount, &sizes);
    blas_.buffer = createBuffer(
        sizes.accelerationStructureSize,
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkAccelerationStructureCreateInfoKHR blasInfo{};
    blasInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    blasInfo.buffer = blas_.buffer.handle;
    blasInfo.size = sizes.accelerationStructureSize;
    blasInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    check(vkCreateAccel_(device_, &blasInfo, nullptr, &blas_.handle),
          "vkCreateAccelerationStructureKHR (BLAS)");
    Buffer scratch = createBuffer(
        sizes.buildScratchSize,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    buildInfo.dstAccelerationStructure = blas_.handle;
    buildInfo.scratchData.deviceAddress =
        bufferDeviceAddress(scratch.handle);
    VkAccelerationStructureBuildRangeInfoKHR range{};
    range.primitiveCount = primitiveCount;
    const VkAccelerationStructureBuildRangeInfoKHR* ranges = &range;
    oneTimeSubmit(device_, graphicsQueue_, graphicsFamily_,
                  [&](VkCommandBuffer cmd) {
                      vkCmdBuildAccel_(cmd, 1, &buildInfo, &ranges);
                  });
    destroyBuffer(scratch);

    // TLAS: capacity for far more bodies than the simulator has.
    tlasInstanceCapacity_ = 512;
    for (std::uint32_t frame = 0; frame < kRtFrames; ++frame) {
        tlasInstances_[frame] = createBuffer(
            tlasInstanceCapacity_ *
                sizeof(VkAccelerationStructureInstanceKHR),
            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        VkAccelerationStructureGeometryInstancesDataKHR instances{};
        instances.sType =
            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
        instances.arrayOfPointers = VK_FALSE;
        instances.data.deviceAddress =
            bufferDeviceAddress(tlasInstances_[frame].handle);
        VkAccelerationStructureGeometryKHR tlasGeometry{};
        tlasGeometry.sType =
            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
        tlasGeometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        tlasGeometry.geometry.instances = instances;
        VkAccelerationStructureBuildGeometryInfoKHR tlasBuild{};
        tlasBuild.sType =
            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
        tlasBuild.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        tlasBuild.flags =
            VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR |
            VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR;
        tlasBuild.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        tlasBuild.geometryCount = 1;
        tlasBuild.pGeometries = &tlasGeometry;
        const auto maxInstances =
            static_cast<std::uint32_t>(tlasInstanceCapacity_);
        VkAccelerationStructureBuildSizesInfoKHR tlasSizes{};
        tlasSizes.sType =
            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
        vkGetAccelBuildSizes_(device_,
                              VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                              &tlasBuild, &maxInstances, &tlasSizes);
        tlas_[frame].buffer = createBuffer(
            tlasSizes.accelerationStructureSize,
            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkAccelerationStructureCreateInfoKHR tlasInfo{};
        tlasInfo.sType =
            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
        tlasInfo.buffer = tlas_[frame].buffer.handle;
        tlasInfo.size = tlasSizes.accelerationStructureSize;
        tlasInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        check(vkCreateAccel_(device_, &tlasInfo, nullptr,
                             &tlas_[frame].handle),
              "vkCreateAccelerationStructureKHR (TLAS)");
        tlasScratch_[frame] = createBuffer(
            tlasSizes.buildScratchSize,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    }

    // Descriptor sets: uniform buffer + TLAS (handle never changes
    // on rebuild, so write once).
    for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = uniformBuffers_[i].handle;
        bufferInfo.range = sizeof(UniformBufferObject);
        VkWriteDescriptorSetAccelerationStructureKHR asWrite{};
        asWrite.sType =
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
        asWrite.accelerationStructureCount = 1;
        asWrite.pAccelerationStructures = &tlas_[i].handle;
        VkWriteDescriptorSet writes[2]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = rtDescriptorSets_[i];
        writes[0].dstBinding = 0;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].descriptorCount = 1;
        writes[0].pBufferInfo = &bufferInfo;
        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].pNext = &asWrite;
        writes[1].dstSet = rtDescriptorSets_[i];
        writes[1].dstBinding = 1;
        writes[1].descriptorType =
            VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        writes[1].descriptorCount = 1;
        vkUpdateDescriptorSets(device_, 2, writes, 0, nullptr);
    }
}

void VulkanRenderer::buildTopLevelAccelerationStructure(
    VkCommandBuffer cmd, const std::vector<RenderBody>& bodies) {
    const std::size_t count =
        std::min(bodies.size(), tlasInstanceCapacity_);
    VkAccelerationStructureDeviceAddressInfoKHR blasAddrInfo{};
    blasAddrInfo.sType =
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
    blasAddrInfo.accelerationStructure = blas_.handle;
    const VkDeviceAddress blasAddress =
        vkGetAccelAddress_(device_, &blasAddrInfo);
    auto* instances = static_cast<VkAccelerationStructureInstanceKHR*>(
        tlasInstances_[currentFrame_].mapped);
    if (instances == nullptr) {
        throw std::runtime_error("TLAS instance buffer is not mapped");
    }
    for (std::size_t i = 0; i < count; ++i) {
        const RenderBody& body = bodies[i];
        const float r = static_cast<float>(body.visualRadiusAu);
        VkAccelerationStructureInstanceKHR inst{};
        inst.transform.matrix[0][0] = r;
        inst.transform.matrix[0][3] =
            static_cast<float>(body.scenePosAu.x);
        inst.transform.matrix[1][1] = r;
        inst.transform.matrix[1][3] =
            static_cast<float>(body.scenePosAu.y);
        inst.transform.matrix[2][2] = r;
        inst.transform.matrix[2][3] =
            static_cast<float>(body.scenePosAu.z);
        inst.instanceCustomIndex = static_cast<std::uint32_t>(i);
        inst.mask = 0xFF;
        inst.instanceShaderBindingTableRecordOffset = 0;
        inst.flags =
            VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        inst.accelerationStructureReference = blasAddress;
        instances[i] = inst;
    }
    VkAccelerationStructureGeometryInstancesDataKHR instancesData{};
    instancesData.sType =
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    instancesData.arrayOfPointers = VK_FALSE;
    instancesData.data.deviceAddress =
        bufferDeviceAddress(tlasInstances_[currentFrame_].handle);
    VkAccelerationStructureGeometryKHR geometry{};
    geometry.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    geometry.geometry.instances = instancesData;
    VkAccelerationStructureBuildGeometryInfoKHR buildInfo{};
    buildInfo.sType =
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    buildInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    buildInfo.flags =
        VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR |
        VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR;
    buildInfo.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    buildInfo.dstAccelerationStructure = tlas_[currentFrame_].handle;
    buildInfo.geometryCount = 1;
    buildInfo.pGeometries = &geometry;
    buildInfo.scratchData.deviceAddress =
        bufferDeviceAddress(tlasScratch_[currentFrame_].handle);
    VkAccelerationStructureBuildRangeInfoKHR range{};
    range.primitiveCount = static_cast<std::uint32_t>(count);
    const VkAccelerationStructureBuildRangeInfoKHR* ranges = &range;
    vkCmdBuildAccel_(cmd, 1, &buildInfo, &ranges);
}

void VulkanRenderer::destroyRayTracingResources() {
    if (device_ == VK_NULL_HANDLE) return;
    if (blas_.handle != VK_NULL_HANDLE && vkDestroyAccel_ != nullptr)
        vkDestroyAccel_(device_, blas_.handle, nullptr);
    blas_.handle = VK_NULL_HANDLE;
    destroyBuffer(blas_.buffer);
    destroyBuffer(rtSphereVertices_);
    destroyBuffer(rtSphereIndices_);
    for (std::uint32_t frame = 0; frame < kRtFrames; ++frame) {
        if (tlas_[frame].handle != VK_NULL_HANDLE &&
            vkDestroyAccel_ != nullptr) {
            vkDestroyAccel_(device_, tlas_[frame].handle, nullptr);
        }
        tlas_[frame].handle = VK_NULL_HANDLE;
        destroyBuffer(tlas_[frame].buffer);
        destroyBuffer(tlasInstances_[frame]);
        destroyBuffer(tlasScratch_[frame]);
    }
}
