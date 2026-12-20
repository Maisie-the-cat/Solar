#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.

#include "../input/evdev_gamepad.h"
#include "../input/gamepad_state.h"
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
// subdivided internally into <= 5-minute leapfrog steps. The date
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
        std::string capturePath;  // .png or .ppm by extension
        double cameraDistanceAu = 14.0;
        std::string followBody;  // empty = orbit the Sun
        int msaaSamples = 4;
        bool rayTracing = false;
        bool includeMoons = true;
        // Automated video: record this many frames to an MP4
        // (ffmpeg) and quit. 0 = disabled.
        int recordFrames = 0;
        int recordFps = 30;
        std::string recordPath;
        // Native gamepad (Steam Deck / generic evdev pad).
        bool gamepadEnabled = true;
        std::string gamepadDevice;  // empty = scan /dev/input
        double gamepadDeadzone = gamepad::kDefaultStickDeadzone;
    };

    explicit MainWindow(const Options& options, QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void onTick();
    void onReset();
    void onZoomIn();
    void onZoomOut();
    void onZoomReset();
    void onScreenshot();
    void onToggleRecording();

private:
    void buildScene(std::vector<RenderBody>& bodies,
                    std::vector<RenderTrail>& trails);
    void updateTrails();
    void updateLabels(bool force);
    std::string dateText() const;
    void buildMenus();
    double framingDistanceAu(int bodyIndex) const;
    bool saveCaptureFrame(const struct CaptureFrame& frame,
                          const std::string& path);
    void startRecording(const std::string& outputPath);
    bool finishRecording();
    // Gamepad: poll backend, apply stick/trigger intent for dt,
    // dispatch discrete actions (menu-aware).
    void pollGamepad(double realDt);
    void handleGamepadAction(gamepad::Action action);
    void followSelectedBody();
    void cycleBody(int direction);
    bool menuIsOpen() const { return openMenuIndex_ >= 0; }
    void openMenu(int index);
    void closeMenu();
    void moveMenuHighlight(int direction);
    void activateMenuHighlight();

    Options options_;
    NBodySimulator simulator_;
    Camera camera_;
    VulkanWindow* vulkanWindow_ = nullptr;
    QWidget* vulkanContainer_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    ControlPanel* panel_ = nullptr;
    QTimer* timer_ = nullptr;
    QElapsedTimer frameClock_;
    QElapsedTimer statsClock_;  // monotonic; drives the 4 Hz stats refresh
    std::vector<std::deque<Vector3D>> trails_;  // scene AU, per body
    std::vector<double> lastTrailSimDay_;       // per body
    bool showMoons_ = true;
    bool showTrails_ = true;
    std::string pendingScreenshotPath_;
    bool recording_ = false;
    std::string recordOutputPath_;
    std::string recordFramesDir_;
    int recordFrameCount_ = 0;
    int recordFps_ = 30;
    class QAction* recordAction_ = nullptr;
    double lastStatsRealSeconds_ = -1e30;
    long long frameCount_ = 0;
    bool dragging_ = false;
    QPoint lastMousePos_;
    EvdevGamepad gamepad_;
    gamepad::ActionTracker gamepadActions_;
    QLabel* gamepadLabel_ = nullptr;
    class QAction* showMoonsAction_ = nullptr;
    class QAction* showTrailsAction_ = nullptr;
    int openMenuIndex_ = -1;  // index into menuBar actions, -1 none
};
