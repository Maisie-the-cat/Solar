#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.

#include "../physics/nbody.h"
#include "../rendering/camera.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QPoint>

#include <deque>
#include <string>
#include <vector>

QT_BEGIN_NAMESPACE
class QLabel;
class QTimer;
QT_END_NAMESPACE

class ControlPanel;
class VulkanWindow;
struct RenderBody;
struct RenderTrail;

// Main window: Vulkan view on the left, control panel on the right.
//
// Time model: the simulation clock is the NBodySimulator's own
// elapsed time. Each timer tick advances it by
// (real seconds since last tick) * (simulated days per second),
// subdivided internally into <= 6-hour leapfrog steps. The date
// shown is epoch + elapsed, so it is always the true simulated
// date. Statistics (energy/momentum) refresh at 4 Hz, not per
// frame, since they are O(N^2) diagnostics.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    struct Options {
        double epochJulianDate = 0.0;  // 0 = now
        double daysPerSecond = 1.0;
        bool startPaused = false;
        bool validationLayers = false;
        // Automated visual verification: after this many frames,
        // capture a PPM to capturePath and quit. 0 = disabled.
        int captureAfterFrames = 0;
        std::string capturePath;
        double cameraDistanceAu = 14.0;
        std::string followBody;  // empty = orbit the Sun
    };

    explicit MainWindow(const Options& options, QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void onTick();
    void onReset();

private:
    void buildScene(std::vector<RenderBody>& bodies,
                    std::vector<RenderTrail>& trails);
    void updateTrails();
    void updateLabels(bool force);
    std::string dateText() const;

    Options options_;
    NBodySimulator simulator_;
    Camera camera_;
    VulkanWindow* vulkanWindow_ = nullptr;
    QWidget* vulkanContainer_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    ControlPanel* panel_ = nullptr;
    QTimer* timer_ = nullptr;
    QElapsedTimer frameClock_;
    std::vector<std::deque<Vector3D>> trails_;  // scene AU, per body
    double lastTrailSimDay_ = -1e30;
    double lastStatsRealSeconds_ = -1e30;
    long long frameCount_ = 0;
    bool dragging_ = false;
    QPoint lastMousePos_;
};
