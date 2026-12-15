// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "vulkan_window.h"

#include "../rendering/camera.h"
#include "../rendering/vulkan_renderer.h"

#include <QResizeEvent>
#include <QVulkanInstance>

VulkanWindow::VulkanWindow(QWindow* parent) : QWindow(parent) {
    setSurfaceType(QSurface::VulkanSurface);
}

VulkanWindow::~VulkanWindow() {
    // Renderer first (it uses the instance/surface), then instance.
    renderer_.reset();
    delete vulkanInstance_;
}

std::string VulkanWindow::initialise(bool enableValidation) {
    vulkanInstance_ = new QVulkanInstance();
    vulkanInstance_->setApiVersion(QVersionNumber(1, 2));
    if (enableValidation) {
        // Only request the layer if it is actually available;
        // requesting a missing layer makes instance creation fail
        // on machines without the Vulkan SDK.
        bool available = false;
        for (const QVulkanLayer& layer : vulkanInstance_->supportedLayers()) {
            if (layer.name == "VK_LAYER_KHRONOS_validation") available = true;
        }
        if (available) {
            vulkanInstance_->setLayers({"VK_LAYER_KHRONOS_validation"});
        }
    }
    if (!vulkanInstance_->create()) {
        return "Could not create a Vulkan instance (error " +
               std::to_string(vulkanInstance_->errorCode()) +
               "). Is a Vulkan driver installed?";
    }
    setVulkanInstance(vulkanInstance_);
    // Force native window/surface creation so surfaceForWindow works.
    create();
    VkSurfaceKHR surface = QVulkanInstance::surfaceForWindow(this);
    if (surface == VK_NULL_HANDLE) {
        return "Could not create a Vulkan surface for the window.";
    }
    try {
        renderer_ = std::make_unique<VulkanRenderer>(
            vulkanInstance_->vkInstance(), surface);
    } catch (const std::exception& e) {
        return e.what();
    }
    const QSize pixelSize = size() * devicePixelRatio();
    renderer_->resize(static_cast<std::uint32_t>(pixelSize.width()),
                      static_cast<std::uint32_t>(pixelSize.height()));
    return "";
}

std::string VulkanWindow::deviceName() const {
    return renderer_ ? renderer_->deviceName() : std::string{};
}

bool VulkanWindow::renderFrame(const Camera& camera,
                               const std::vector<RenderBody>& bodies,
                               const std::vector<RenderTrail>& trails,
                               CaptureFrame* capture) {
    if (!renderer_ || !isExposed()) return false;
    const Vector3D lightPos =
        bodies.empty() ? Vector3D{} : bodies.front().scenePosAu;
    return renderer_->drawFrame(camera, bodies, trails, lightPos, capture);
}

void VulkanWindow::setMsaaSamples(int samples) {
    if (renderer_) renderer_->setMsaaSamples(samples);
}
int VulkanWindow::msaaSamples() const {
    return renderer_ ? renderer_->msaaSamples() : 1;
}
int VulkanWindow::maxMsaaSamples() const {
    return renderer_ ? renderer_->maxMsaaSamples() : 1;
}
bool VulkanWindow::rayTracingSupported() const {
    return renderer_ && renderer_->rayTracingSupported();
}
bool VulkanWindow::rayTracingEnabled() const {
    return renderer_ && renderer_->rayTracingEnabled();
}
void VulkanWindow::setRayTracingEnabled(bool enabled) {
    if (renderer_) renderer_->setRayTracingEnabled(enabled);
}

void VulkanWindow::exposeEvent(QExposeEvent* event) {
    QWindow::exposeEvent(event);
    if (renderer_ && isExposed()) {
        const QSize pixelSize = size() * devicePixelRatio();
        renderer_->resize(static_cast<std::uint32_t>(pixelSize.width()),
                          static_cast<std::uint32_t>(pixelSize.height()));
    }
}

void VulkanWindow::resizeEvent(QResizeEvent* event) {
    QWindow::resizeEvent(event);
    if (renderer_) {
        const QSize pixelSize = event->size() * devicePixelRatio();
        renderer_->resize(static_cast<std::uint32_t>(pixelSize.width()),
                          static_cast<std::uint32_t>(pixelSize.height()));
    }
}
