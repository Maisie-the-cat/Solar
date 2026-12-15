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
    for (Buffer& b : uniformBuffers_) destroyBuffer(b);
    if (descriptorPool_ != VK_NULL_HANDLE)
        vkDestroyDescriptorPool(device_, descriptorPool_, nullptr);
    if (bodyPipeline_ != VK_NULL_HANDLE)
        vkDestroyPipeline(device_, bodyPipeline_, nullptr);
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
        for (const auto& e : exts) {
            if (std::strcmp(e.extensionName,
                            VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0)
                hasSwapchain = true;
        }
        if (!hasSwapchain) continue;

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
        if (score > bestScore) {
            bestScore = score;
            physicalDevice_ = candidate;
            deviceName_ = props.deviceName;
            graphicsFamily_ = static_cast<std::uint32_t>(graphics);
            presentFamily_ = static_cast<std::uint32_t>(present);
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
    const char* extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.queueCreateInfoCount = static_cast<std::uint32_t>(queueInfos.size());
    info.pQueueCreateInfos = queueInfos.data();
    info.enabledExtensionCount = 1;
    info.ppEnabledExtensionNames = extensions;
    check(vkCreateDevice(physicalDevice_, &info, nullptr, &device_),
          "vkCreateDevice");
    vkGetDeviceQueue(device_, graphicsFamily_, 0, &graphicsQueue_);
    vkGetDeviceQueue(device_, presentFamily_, 0, &presentQueue_);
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
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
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
    std::memcpy(staging.mapped, data, static_cast<std::size_t>(size));
    Buffer deviceBuffer = createBuffer(
        size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    VkCommandPool pool = VK_NULL_HANDLE;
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

void VulkanRenderer::createSwapchain() {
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
    depthInfo.samples = VK_SAMPLE_COUNT_1_BIT;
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

    // Render pass (needs the swapchain + depth formats).
    if (renderPass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device_, renderPass_, nullptr);
        renderPass_ = VK_NULL_HANDLE;
    }
    VkAttachmentDescription attachments[2]{};
    attachments[0].format = swapchainFormat_;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[1].format = depthFormat_;
    attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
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
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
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
    passInfo.attachmentCount = 2;
    passInfo.pAttachments = attachments;
    passInfo.subpassCount = 1;
    passInfo.pSubpasses = &subpass;
    passInfo.dependencyCount = 1;
    passInfo.pDependencies = &dependency;
    check(vkCreateRenderPass(device_, &passInfo, nullptr, &renderPass_),
          "vkCreateRenderPass");

    framebuffers_.resize(actualCount);
    for (std::uint32_t i = 0; i < actualCount; ++i) {
        VkImageView fbAttachments[2] = {swapchainViews_[i], depthView_};
        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = renderPass_;
        fbInfo.attachmentCount = 2;
        fbInfo.pAttachments = fbAttachments;
        fbInfo.width = extent_.width;
        fbInfo.height = extent_.height;
        fbInfo.layers = 1;
        check(vkCreateFramebuffer(device_, &fbInfo, nullptr,
                                  &framebuffers_[i]),
              "vkCreateFramebuffer");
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
    for (VkPipeline* p : {&bodyPipeline_, &ringPipeline_, &trailPipeline_,
                          &starPipeline_}) {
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
    }

    VkShaderModule bodyVert =
        createShaderModule(shaders::body_vert, shaders::body_vert_size);
    VkShaderModule bodyFrag =
        createShaderModule(shaders::body_frag, shaders::body_frag_size);
    VkShaderModule trailVert =
        createShaderModule(shaders::trail_vert, shaders::trail_vert_size);
    VkShaderModule trailFrag =
        createShaderModule(shaders::trail_frag, shaders::trail_frag_size);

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
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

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
            indices.insert(indices.end(), {a, b, a + 1, b, b + 1, a + 1});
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

    VkClearValue clears[2]{};
    clears[0].color = {{0.008f, 0.010f, 0.022f, 1.0f}};  // deep space
    clears[1].depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo passBegin{};
    passBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    passBegin.renderPass = renderPass_;
    passBegin.framebuffer = framebuffers_[imageIndex];
    passBegin.renderArea = {{0, 0}, extent_};
    passBegin.clearValueCount = 2;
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
    destroyBuffer(starVertices_);
        trailCapacityVertices_ = totalTrailVertices * 2;
        trailVertices_ = createBuffer(
            trailCapacityVertices_ * sizeof(TrailVertex),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    if (totalTrailVertices > 0) {
        auto* dst = static_cast<TrailVertex*>(trailVertices_.mapped);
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
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bodyPipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            pipelineLayout_, 0, 1,
                            &descriptorSets_[currentFrame_], 0, nullptr);
    VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &sphereVertices_.handle, &zero);
    vkCmdBindIndexBuffer(cmd, sphereIndices_.handle, 0, VK_INDEX_TYPE_UINT32);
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
        vkCmdPushConstants(cmd, pipelineLayout_, VK_SHADER_STAGE_VERTEX_BIT,
                           0, sizeof(push), &push);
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
                               const std::string& capturePpmPath) {
    if (requestedWidth_ == 0 || requestedHeight_ == 0) return false;
    if (swapchainDirty_ || swapchain_ == VK_NULL_HANDLE) {
        recreateSwapchain();
    }
    const bool capture = !capturePpmPath.empty();
    if (capture && !captureSupported_) {
        throw std::runtime_error(
            "Vulkan: swapchain does not support TRANSFER_SRC capture");
    }
    if (capture) {
        const VkDeviceSize needed =
            static_cast<VkDeviceSize>(extent_.width) * extent_.height * 4;
        if (captureBuffer_.size < needed) {
            vkDeviceWaitIdle(device_);
            destroyBuffer(captureBuffer_);
            captureBuffer_ = createBuffer(
                needed, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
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
    ubo.lightPos[3] = 1.0f;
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
        writeCapturePpm(capturePpmPath);
    }

    currentFrame_ = (currentFrame_ + 1) % kFramesInFlight;
    return true;
}

void VulkanRenderer::writeCapturePpm(const std::string& path) {
    const auto* pixels = static_cast<const std::uint8_t*>(captureBuffer_.mapped);
    const bool bgra = (swapchainFormat_ == VK_FORMAT_B8G8R8A8_SRGB ||
                       swapchainFormat_ == VK_FORMAT_B8G8R8A8_UNORM);
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("cannot open capture file: " + path);
    out << "P6\n" << extent_.width << ' ' << extent_.height << "\n255\n";
    for (std::uint32_t i = 0; i < extent_.width * extent_.height; ++i) {
        const std::uint8_t* p = pixels + static_cast<std::size_t>(i) * 4;
        const char rgb[3] = {static_cast<char>(bgra ? p[2] : p[0]),
                             static_cast<char>(p[1]),
                             static_cast<char>(bgra ? p[0] : p[2])};
        out.write(rgb, 3);
    }
    if (!out) throw std::runtime_error("failed writing capture: " + path);
}
