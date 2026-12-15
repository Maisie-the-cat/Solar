#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.

#include <QWindow>

#include <memory>
#include <string>
#include <vector>

class VulkanRenderer;
#include "../rendering/scene.h"
class Camera;

// QWindow hosting the Vulkan surface. Owns the QVulkanInstance and
// the VulkanRenderer. Rendering is driven explicitly by the main
// window's timer calling renderFrame(); expose/resize events only
// update the renderer's requested size.
class VulkanWindow : public QWindow {
    Q_OBJECT
public:
    explicit VulkanWindow(QWindow* parent = nullptr);
    ~VulkanWindow() override;

    // Create instance + surface + renderer. Returns an empty string
    // on success or a human-readable error (no Vulkan driver, no
    // suitable device, ...) -- the caller shows it instead of
    // crashing or presenting a black rectangle.
    std::string initialise(bool enableValidation);

    bool isInitialised() const { return renderer_ != nullptr; }
    std::string deviceName() const;

    // Draw one frame; optionally capture it as RGBA pixels.
    bool renderFrame(const Camera& camera,
                     const std::vector<RenderBody>& bodies,
                     const std::vector<RenderTrail>& trails,
                     struct CaptureFrame* capture = nullptr);

    void setMsaaSamples(int samples);
    int msaaSamples() const;
    int maxMsaaSamples() const;
    bool rayTracingSupported() const;
    bool rayTracingEnabled() const;
    void setRayTracingEnabled(bool enabled);

protected:
    void exposeEvent(QExposeEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    class QVulkanInstance* vulkanInstance_ = nullptr;
    std::unique_ptr<VulkanRenderer> renderer_;
};
