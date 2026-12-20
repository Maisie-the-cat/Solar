// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "main_window.h"

#include "../data/planetary_data.h"
#include "../rendering/scene.h"
#ifdef WITH_VULKAN
#include "../rendering/vulkan_renderer.h"
#endif
#include "../utils/constants.h"
#include "control_panel.h"
#ifdef WITH_VULKAN
#include "vulkan_window.h"
#endif

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QImage>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QStatusBar>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>

#include <cmath>
#include <cstdio>

namespace {
constexpr std::size_t kMaxTrailPoints = 480;
constexpr double kTrailIntervalDays = 1.0;
// Ring axial tilts (degrees, display only): Saturn 26.7, Uranus 97.8.
// Point the camera roughly sunward of the followed body (offset
// for a visible terminator) so follow views start lit, not dark.
void aimCameraSunward(Camera& camera, const Planet& body,
                      const Planet& sun) {
    const Vector3D dir =
        Camera::toSceneAu(sun.position - body.position);
    const double len = dir.magnitude();
    if (len <= 0.0) return;
    const double pitch = std::clamp(
        std::asin(std::clamp(dir.y / len, -1.0, 1.0)), -0.9, 0.9);
    const double yaw = std::atan2(dir.x, dir.z) + 0.5;
    camera.setYawPitch(yaw, pitch);
}
double ringTiltFor(const std::string& name) {
    if (name == "Saturn") return 26.7;
    if (name == "Uranus") return 97.8;
    return 0.0;
}
}  // namespace

MainWindow::MainWindow(const Options& options, QWidget* parent)
    : QMainWindow(parent), options_(options) {
    setWindowTitle(tr("Solar System Simulator"));
    resize(1280, 800);

    const double epoch = options_.epochJulianDate > 0.0
                             ? options_.epochJulianDate
                             : PlanetaryData::julianDateNow();
    simulator_.initializeSolarSystem(epoch, options_.includeMoons);
    trails_.assign(simulator_.bodies().size(), {});
    lastTrailSimDay_.assign(simulator_.bodies().size(), -1e30);
    camera_.setDistanceAu(options_.cameraDistanceAu);

    auto* central = new QWidget(this);
    auto* layout = new QHBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);

    std::string vulkanError;
#ifdef WITH_VULKAN
    vulkanWindow_ = new VulkanWindow();
    vulkanError = vulkanWindow_->initialise(options_.validationLayers);
    if (vulkanError.empty()) {
        vulkanWindow_->setMsaaSamples(options_.msaaSamples);
        vulkanWindow_->setRayTracingEnabled(options_.rayTracing);
    }
#else
    vulkanError = "This build was configured without Vulkan "
                  "(-DWITH_VULKAN=OFF).";
#endif
    if (vulkanError.empty()) {
#ifdef WITH_VULKAN
        vulkanContainer_ = QWidget::createWindowContainer(vulkanWindow_,
                                                          central);
#endif
        vulkanContainer_->setMinimumSize(480, 360);
        vulkanContainer_->setFocusPolicy(Qt::StrongFocus);
        vulkanContainer_->installEventFilter(this);
        layout->addWidget(vulkanContainer_, 1);
    } else {
        // Honest failure surface: explain, do not fake a renderer.
        errorLabel_ = new QLabel(
            tr("Vulkan rendering is unavailable on this machine.\n\n%1\n\n"
               "The physics core is unaffected; run with --console "
               "for the text simulation.")
                .arg(QString::fromStdString(vulkanError)),
            central);
        errorLabel_->setWordWrap(true);
        errorLabel_->setAlignment(Qt::AlignCenter);
        layout->addWidget(errorLabel_, 1);
    }

    panel_ = new ControlPanel(central);
    std::vector<std::string> names;
    for (const Planet& b : simulator_.bodies()) {
        names.push_back(b.isMoon ? "  " + b.name + " (" + b.parentName + ")"
                                 : b.name);
    }
    panel_->setBodyNames(names);
    if (!vulkanError.empty()) {
        panel_->setDeviceText("Renderer: unavailable");
    } else {
#ifdef WITH_VULKAN
        panel_->setDeviceText("Renderer: Vulkan on " +
                              vulkanWindow_->deviceName());
#endif
    }
    panel_->setPlaying(!options_.startPaused);
    if (!options_.followBody.empty()) {
        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            if (names[i] == options_.followBody) {
                panel_->setSelectedBody(i);
                panel_->setCameraModeIndex(1);  // Follow body
                camera_.setMode(CameraMode::Follow);
                if (options_.cameraDistanceAu >= 14.0) {
                    camera_.setDistanceAu(framingDistanceAu(i));
                }
                aimCameraSunward(camera_, simulator_.bodies()[i],
                                 simulator_.bodies().front());
            }
        }
    }
    layout->addWidget(panel_);
    setCentralWidget(central);

    connect(panel_, &ControlPanel::resetClicked, this,
            &MainWindow::onReset);
    connect(panel_, &ControlPanel::cameraModeChanged, this,
            [this](int index) {
                camera_.resetPan();
                camera_.setMode(index == 1   ? CameraMode::Follow
                                : index == 2 ? CameraMode::TopDown
                                             : CameraMode::Orbit);
                if (index == 1) {
                    const int body = panel_->selectedBodyIndex();
                    if (body >= 0 &&
                        body < static_cast<int>(simulator_.bodies().size())) {
                        camera_.setDistanceAu(framingDistanceAu(body));
                        aimCameraSunward(camera_,
                                         simulator_.bodies()[body],
                                         simulator_.bodies().front());
                    }
                }
            });
    connect(panel_, &ControlPanel::bodySelected, this, [this](int) {
        updateLabels(true);
    });

    statsClock_.start();
    buildMenus();
    gamepad_.setEnabled(options_.gamepadEnabled);
    if (!options_.gamepadDevice.empty())
        gamepad_.setPinnedPath(options_.gamepadDevice);
    gamepadLabel_ = new QLabel(this);
    statusBar()->addPermanentWidget(gamepadLabel_);
    gamepad_.poll();
    gamepadLabel_->setText(
        QString::fromStdString(gamepad_.statusText()));
    updateTrails();
    updateLabels(true);
    if (options_.recordFrames > 0 && !options_.recordPath.empty()) {
        recordFps_ = options_.recordFps;
        startRecording(options_.recordPath);
    }

    timer_ = new QTimer(this);
    timer_->setInterval(16);  // ~60 fps target
    connect(timer_, &QTimer::timeout, this, &MainWindow::onTick);
    frameClock_.start();
    timer_->start();
}

MainWindow::~MainWindow() = default;

std::string MainWindow::dateText() const {
    int year, month, day;
    double hour;
    PlanetaryData::calendarFromJulian(simulator_.currentJulianDate(),
                                      year, month, day, hour);
    const int hh = static_cast<int>(hour);
    const int mm = static_cast<int>((hour - hh) * 60.0);
    char buffer[160];
    std::snprintf(buffer, sizeof(buffer),
                  "Date (UTC): %04d-%02d-%02d %02d:%02d\n"
                  "Elapsed: %.2f days since epoch",
                  year, month, day, hh, mm,
                  simulator_.elapsedSeconds() / Constants::SECONDS_PER_DAY);
    return buffer;
}

void MainWindow::updateTrails() {
    const double simDay =
        simulator_.elapsedSeconds() / Constants::SECONDS_PER_DAY;
    const auto& bodies = simulator_.bodies();
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        // Trail sampling scaled to the orbit: fast moons need
        // sub-day points, outer planets are fine with days.
        double interval = kTrailIntervalDays;
        if (bodies[i].orbitalPeriodDays > 0.0) {
            interval = std::clamp(bodies[i].orbitalPeriodDays / 240.0,
                                  0.005, 4.0);
        }
        if (std::abs(simDay - lastTrailSimDay_[i]) < interval &&
            lastTrailSimDay_[i] > -1e29) {
            continue;
        }
        lastTrailSimDay_[i] = simDay;
        // Store trails relative to the parent (moons) or the Sun
        // (planets), so follow views show clean orbits instead of
        // the parent's motion smeared across the frame.
        Vector3D reference = bodies.front().position;
        if (bodies[i].isMoon) {
            if (const Planet* parent = simulator_.find(bodies[i].parentName)) {
                reference = parent->position;
            }
        }
        trails_[i].push_back(
            Camera::toSceneAu(bodies[i].position - reference));
        while (trails_[i].size() > kMaxTrailPoints) trails_[i].pop_front();
    }
}

void MainWindow::buildScene(std::vector<RenderBody>& bodies,
                            std::vector<RenderTrail>& trails) {
    bodies.clear();
    trails.clear();
    const auto& simBodies = simulator_.bodies();
    const Vector3D camPos = camera_.positionAu();
    for (std::size_t i = 0; i < simBodies.size(); ++i) {
        const Planet& b = simBodies[i];
        if (b.isMoon && !showMoons_) continue;
        RenderBody rb;
        rb.scenePosAu = Camera::toSceneAu(b.position);
        // Distance-aware visual size: at system scale bodies use
        // the documented exaggerated scale; zoomed into a planet
        // system they shrink toward true size so moons orbit
        // outside the rendered planet instead of inside it.
        const double camDist = (rb.scenePosAu - camPos).magnitude();
        const double trueRadiusAu = b.radiusKm * 1000.0 / Constants::AU;
        const double base = visualRadiusAu(b.radiusKm, b.emissive);
        const double cap = b.isMoon ? std::min(base, 0.015) : base;
        const double floorAu =
            b.emissive ? std::min(0.02, cap)
                       : std::min(trueRadiusAu * 2.0, cap);
        const double scaled =
            camDist * (b.emissive ? 0.03 : b.isMoon ? 0.006 : 0.02);
        rb.visualRadiusAu = std::clamp(scaled, floorAu, cap);
        rb.color = b.color;
        rb.emissive = b.emissive;
        rb.hasRings = b.hasRings;
        rb.ringTiltDegrees = ringTiltFor(b.name);
        rb.ringOpacity = (b.name == "Uranus") ? 0.35 : 0.85;
        bodies.push_back(rb);

        const bool moonTrailVisible =
            !b.isMoon || camera_.distanceAu() < 1.0;
        if (showTrails_ && moonTrailVisible && !b.emissive &&
            trails_[i].size() >= 2) {
            RenderTrail trail;
            Vector3D referenceScene =
                Camera::toSceneAu(simBodies.front().position);
            if (b.isMoon) {
                if (const Planet* parent = simulator_.find(b.parentName)) {
                    referenceScene = Camera::toSceneAu(parent->position);
                }
            }
            trail.pointsAu.reserve(trails_[i].size());
            for (const Vector3D& point : trails_[i]) {
                trail.pointsAu.push_back(point + referenceScene);
            }
            trail.color = b.color;
            trails.push_back(std::move(trail));
        }
    }
}

void MainWindow::updateLabels(bool force) {
    const double realSeconds = statsClock_.elapsed() / 1000.0;
    if (!force && realSeconds - lastStatsRealSeconds_ < 0.25) return;
    lastStatsRealSeconds_ = realSeconds;

    panel_->setDateText(dateText());
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer),
                  "Total energy: %.6e J\nTotal momentum: %.3e kg m/s",
                  simulator_.totalEnergy(),
                  simulator_.totalMomentum().magnitude());
    panel_->setStatsText(buffer);

    const int index = panel_->selectedBodyIndex();
    if (index >= 0 &&
        index < static_cast<int>(simulator_.bodies().size())) {
        const Planet& b = simulator_.bodies()[index];
        const Planet& sun = simulator_.bodies().front();
        const double distAu =
            (b.position - sun.position).magnitude() / Constants::AU;
        const double speedKmS = b.velocity.magnitude() / 1000.0;
        const std::string moonSuffix =
            b.isMoon ? " (moon of " + b.parentName + ")" : "";
        std::snprintf(buffer, sizeof(buffer),
                      "%s%s\nDistance from Sun: %.4f AU\n"
                      "Orbital speed: %.2f km/s\n"
                      "Mass: %.4e kg\nMean radius: %.0f km\n"
                      "Orbital period: %.4g days",
                      b.name.c_str(), moonSuffix.c_str(),
                      distAu, speedKmS, b.mass, b.radiusKm,
                      b.orbitalPeriodDays);
        panel_->setBodyInfoText(buffer);
    }
}

void MainWindow::onTick() {
    const double realDt = frameClock_.restart() / 1000.0;
    pollGamepad(realDt);
    if (panel_->isPlaying()) {
        const double simDays = realDt * panel_->daysPerSecond();
        // Cap one tick at 2 simulated days: with moons the
        // internal step is 5 minutes, so this bounds a tick to
        // 576 leapfrog steps and keeps the frame rate usable at
        // high requested speeds (effective speed saturates).
        const double capped = std::min(simDays, 2.0);
        simulator_.advance(capped * Constants::SECONDS_PER_DAY);
        updateTrails();
    }

    // Camera target follows the selected body in Follow mode; in
    // Orbit/TopDown it stays on the Sun (near the barycentre).
    const auto& bodies = simulator_.bodies();
    int targetIndex = 0;
    if (camera_.mode() == CameraMode::Follow) {
        targetIndex = std::max(0, panel_->selectedBodyIndex());
    }
    if (targetIndex < static_cast<int>(bodies.size())) {
        camera_.setTargetAu(
            Camera::toSceneAu(bodies[targetIndex].position));
    }
    if (vulkanContainer_ != nullptr && vulkanContainer_->height() > 0) {
        camera_.setAspectRatio(
            static_cast<double>(vulkanContainer_->width()) /
            static_cast<double>(vulkanContainer_->height()));
    }

    std::vector<RenderBody> renderBodies;
    std::vector<RenderTrail> renderTrails;
    buildScene(renderBodies, renderTrails);

    ++frameCount_;
    const bool automatedCapture =
        options_.captureAfterFrames > 0 &&
        frameCount_ >= options_.captureAfterFrames;
    const bool wantCapture = automatedCapture ||
                             !pendingScreenshotPath_.empty() || recording_;
    CaptureFrame captured;
    try {
#ifdef WITH_VULKAN
        if (vulkanWindow_ != nullptr) {
            vulkanWindow_->renderFrame(camera_, renderBodies, renderTrails,
                                       wantCapture ? &captured : nullptr);
        } else if (wantCapture) {
            throw std::runtime_error("capture requested but Vulkan "
                                     "renderer is unavailable");
        }
#else
        if (wantCapture) {
            throw std::runtime_error("capture requested but this build "
                                     "has no Vulkan renderer");
        }
#endif
    } catch (const std::exception& e) {
        timer_->stop();
        panel_->setDeviceText(std::string("Renderer error: ") + e.what());
        if (automatedCapture || recording_) QApplication::exit(2);
        return;
    }
    updateLabels(false);

    if (wantCapture && captured.width > 0) {
        if (automatedCapture) {
            if (!saveCaptureFrame(captured, options_.capturePath)) {
                QApplication::exit(3);
                return;
            }
            QApplication::quit();
            return;
        }
        if (!pendingScreenshotPath_.empty()) {
            const std::string path = pendingScreenshotPath_;
            pendingScreenshotPath_.clear();
            if (saveCaptureFrame(captured, path)) {
                statusBar()->showMessage(
                    tr("Screenshot saved to %1")
                        .arg(QString::fromStdString(path)),
                    5000);
            } else {
                QMessageBox::warning(this, tr("Screenshot failed"),
                                     tr("Could not save %1")
                                         .arg(QString::fromStdString(path)));
            }
        }
        if (recording_) {
            char name[64];
            std::snprintf(name, sizeof(name), "/frame_%05d.png",
                          recordFrameCount_++);
            saveCaptureFrame(captured, recordFramesDir_ + name);
            if (options_.recordFrames > 0 &&
                recordFrameCount_ >= options_.recordFrames) {
                const bool ok = finishRecording();
                QApplication::exit(ok ? 0 : 4);
            }
        }
    }
}

void MainWindow::onReset() {
    simulator_.reset();
    for (auto& trail : trails_) trail.clear();
    lastTrailSimDay_.assign(simulator_.bodies().size(), -1e30);
    updateTrails();
    updateLabels(true);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == vulkanContainer_) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton) {
                dragging_ = true;
                lastMousePos_ = mouse->pos();
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            dragging_ = false;
        } else if (event->type() == QEvent::MouseMove && dragging_) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            const QPoint delta = mouse->pos() - lastMousePos_;
            lastMousePos_ = mouse->pos();
            camera_.rotate(-delta.x() * 0.005, delta.y() * 0.005);
        } else if (event->type() == QEvent::Wheel) {
            auto* wheel = static_cast<QWheelEvent*>(event);
            const double steps = wheel->angleDelta().y() / 120.0;
            camera_.zoom(std::pow(1.15, steps));
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space) {
        panel_->setPlaying(!panel_->isPlaying());
    } else if (event->key() == Qt::Key_R) {
        onReset();
    } else if (event->key() == Qt::Key_Plus ||
               event->key() == Qt::Key_Equal) {
        onZoomIn();
    } else if (event->key() == Qt::Key_Minus) {
        onZoomOut();
    } else if (event->key() == Qt::Key_0) {
        onZoomReset();
    } else {
        QMainWindow::keyPressEvent(event);
    }
}

// ------------------------------------------------------------------
// Menus: File (screenshot/video/quit), View (zoom, moons, trails),
// Render (anti-aliasing, ray tracing), Help.

void MainWindow::buildMenus() {
    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));
    QAction* screenshot = fileMenu->addAction(tr("Take &Screenshot..."));
    screenshot->setShortcut(QKeySequence(tr("Ctrl+Shift+S")));
    connect(screenshot, &QAction::triggered, this,
            &MainWindow::onScreenshot);
    recordAction_ = fileMenu->addAction(tr("Start &Video Recording..."));
    recordAction_->setShortcut(QKeySequence(tr("Ctrl+Shift+R")));
    connect(recordAction_, &QAction::triggered, this,
            &MainWindow::onToggleRecording);
    fileMenu->addSeparator();
    QAction* quit = fileMenu->addAction(tr("&Quit"));
    quit->setShortcut(QKeySequence::Quit);
    connect(quit, &QAction::triggered, this, &QWidget::close);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    QAction* zoomIn = viewMenu->addAction(tr("Zoom &In"));
    zoomIn->setShortcut(QKeySequence::ZoomIn);
    connect(zoomIn, &QAction::triggered, this, &MainWindow::onZoomIn);
    QAction* zoomOut = viewMenu->addAction(tr("Zoom &Out"));
    zoomOut->setShortcut(QKeySequence::ZoomOut);
    connect(zoomOut, &QAction::triggered, this, &MainWindow::onZoomOut);
    QAction* zoomReset = viewMenu->addAction(tr("&Reset Zoom"));
    zoomReset->setShortcut(QKeySequence(tr("Ctrl+0")));
    connect(zoomReset, &QAction::triggered, this, &MainWindow::onZoomReset);
    QAction* speedUp = viewMenu->addAction(tr("Simulation Speed &Up"));
    connect(speedUp, &QAction::triggered, this,
            [this] { panel_->adjustSpeedSteps(4); });
    QAction* speedDown = viewMenu->addAction(tr("Simulation Speed &Down"));
    connect(speedDown, &QAction::triggered, this,
            [this] { panel_->adjustSpeedSteps(-4); });
    viewMenu->addSeparator();
    QAction* showMoons = viewMenu->addAction(tr("Show &Moons"));
    showMoonsAction_ = showMoons;
    showMoons->setCheckable(true);
    showMoons->setChecked(showMoons_);
    connect(showMoons, &QAction::toggled, this,
            [this](bool on) { showMoons_ = on; });
    QAction* showTrails = viewMenu->addAction(tr("Show Orbit &Trails"));
    showTrailsAction_ = showTrails;
    showTrails->setCheckable(true);
    showTrails->setChecked(showTrails_);
    connect(showTrails, &QAction::toggled, this,
            [this](bool on) { showTrails_ = on; });

    QMenu* renderMenu = menuBar()->addMenu(tr("&Render"));
    QMenu* aaMenu = renderMenu->addMenu(tr("&Anti-Aliasing (MSAA)"));
    auto* aaGroup = new QActionGroup(this);
    aaGroup->setExclusive(true);
#ifdef WITH_VULKAN
    const int maxMsaa =
        vulkanWindow_ != nullptr ? vulkanWindow_->maxMsaaSamples() : 1;
#else
    const int maxMsaa = 1;
#endif
    for (int samples : {1, 2, 4, 8}) {
        QAction* action = aaMenu->addAction(
            samples == 1 ? tr("&Off") : tr("%1x MSAA").arg(samples));
        action->setCheckable(true);
        action->setEnabled(samples <= maxMsaa);
        if (samples > maxMsaa) {
            action->setToolTip(
                tr("Not supported by this GPU (max %1x)").arg(maxMsaa));
        }
        aaGroup->addAction(action);
        if (samples == options_.msaaSamples ||
            (samples == maxMsaa && options_.msaaSamples > maxMsaa)) {
            action->setChecked(true);
        }
        connect(action, &QAction::triggered, this, [this, samples] {
#ifdef WITH_VULKAN
            if (vulkanWindow_ != nullptr) {
                vulkanWindow_->setMsaaSamples(samples);
                statusBar()->showMessage(
                    tr("Anti-aliasing: %1")
                        .arg(samples == 1
                                 ? tr("off")
                                 : tr("%1x MSAA").arg(samples)),
                    3000);
            }
#else
            (void)samples;
#endif
        });
    }
    QAction* rayTracing = renderMenu->addAction(tr("&Ray-Traced Shadows"));
    rayTracing->setCheckable(true);
#ifdef WITH_VULKAN
    const bool rtSupported =
        vulkanWindow_ != nullptr && vulkanWindow_->rayTracingSupported();
#else
    const bool rtSupported = false;
#endif
    rayTracing->setEnabled(rtSupported);
    rayTracing->setChecked(rtSupported && options_.rayTracing);
    if (!rtSupported) {
        rayTracing->setToolTip(
            tr("This GPU/driver does not expose VK_KHR_ray_query; "
               "the raster renderer is used instead."));
        rayTracing->setText(tr("&Ray-Traced Shadows (unsupported)"));
    }
    connect(rayTracing, &QAction::toggled, this, [this](bool on) {
#ifdef WITH_VULKAN
        if (vulkanWindow_ != nullptr) {
            vulkanWindow_->setRayTracingEnabled(on);
            statusBar()->showMessage(
                on ? tr("Ray-traced shadows on (VK_KHR_ray_query)")
                   : tr("Ray-traced shadows off"),
                3000);
        }
#else
        (void)on;
#endif
    });

    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    QAction* about = helpMenu->addAction(tr("&About"));
    connect(about, &QAction::triggered, this, [this] {
        QMessageBox::about(
            this, tr("About Solar System Simulator"),
            tr("Newtonian N-body solar system: Sun, 8 planets and "
               "62 moons with real masses and JPL mean-element "
               "initial conditions, rendered with Vulkan "
               "(optional MSAA and ray-traced shadows). "
               "GPL-3.0-or-later. See README.md for accuracy "
               "limits, controls and capture/video details."));
    });
    QAction* gamepadHelp =
        helpMenu->addAction(tr("&Gamepad / Steam Deck Controls"));
    connect(gamepadHelp, &QAction::triggered, this, [this] {
        QMessageBox::information(
            this, tr("Gamepad / Steam Deck Controls"),
            tr("Native evdev gamepad input (no Steam Input needed). "
               "Real Steam Deck hardware is unverified; see "
               "README.md.\n\n"
               "Left stick: orbit camera\n"
               "Right stick: pan view (R3 resets pan)\n"
               "RT / LT: zoom in / out (analog)\n"
               "A: follow selected body    B: back to Sun orbit\n"
               "X: toggle moons    Y: toggle orbit trails\n"
               "LB / RB: previous / next body (hold to repeat)\n"
               "Start: pause / resume\n"
               "Select/View: cycle Orbit / Follow / Top-down\n"
               "L3: reset zoom\n"
               "D-pad: open and navigate menus; A activates, "
               "B closes (while a menu is open)"));
    });
    // Track which top-level menu is open (mouse or D-pad) so
    // D-pad navigation and A/B act on it.
    const QList<QAction*> topActions = menuBar()->actions();
    for (int i = 0; i < topActions.size(); ++i) {
        QMenu* menu = topActions[i]->menu();
        if (menu == nullptr) continue;
        connect(menu, &QMenu::aboutToShow, this,
                [this, i] { openMenuIndex_ = i; });
        connect(menu, &QMenu::aboutToHide, this, [this, i] {
            if (openMenuIndex_ == i) openMenuIndex_ = -1;
        });
    }
    statusBar()->showMessage(
        tr("Drag to orbit, mouse wheel or View menu to zoom, "
           "Space to pause. Gamepad: see Help menu."));
}

double MainWindow::framingDistanceAu(int bodyIndex) const {
    const auto& bodies = simulator_.bodies();
    if (bodyIndex < 0 ||
        bodyIndex >= static_cast<int>(bodies.size())) {
        return 14.0;
    }
    const Planet& body = bodies[bodyIndex];
    if (body.emissive) return 14.0;
    if (body.isMoon) {
        return std::max(0.0015, body.semiMajorAxisKm * 1000.0 /
                                    Constants::AU * 0.6);
    }
    // Frame the planet plus its regular moon system (irregulars
    // with periods over 100 days would force a useless wide shot).
    double outerAu = 0.0;
    for (const Planet& b : bodies) {
        if (b.isMoon && b.parentName == body.name &&
            b.orbitalPeriodDays < 100.0) {
            outerAu = std::max(outerAu, b.semiMajorAxisKm * 1000.0 /
                                            Constants::AU);
        }
    }
    const double trueRadiusAu = body.radiusKm * 1000.0 / Constants::AU;
    return std::max({outerAu * 1.7, trueRadiusAu * 30.0, 0.0015});
}


// ------------------------------------------------------------------
// Native gamepad input (Steam Deck / generic evdev pad).
// Mapping is documented in README and Help -> Gamepad Controls;
// the pure mapping logic lives in src/input/gamepad_state.* and
// the device backend in src/input/evdev_gamepad.*.

void MainWindow::pollGamepad(double realDt) {
    if (gamepad_.poll() && gamepadLabel_ != nullptr) {
        gamepadLabel_->setText(
            QString::fromStdString(gamepad_.statusText()));
    }
    const gamepad::State& state = gamepad_.state();
    const double nowSeconds = statsClock_.elapsed() / 1000.0;
    if (!state.connected) {
        gamepadActions_.poll(state, nowSeconds);  // clears history
        return;
    }
    // Continuous sticks/triggers, scaled by real dt (clamped so a
    // stalled frame cannot fling the camera). Suppressed while a
    // menu is open so the view does not drift during navigation.
    const double dt = std::clamp(realDt, 0.0, 0.1);
    if (dt > 0.0 && !menuIsOpen()) {
        const gamepad::Intent intent =
            gamepad::computeIntent(state, options_.gamepadDeadzone);
        camera_.rotate(intent.orbitYawRadPerSecond * dt,
                       intent.orbitPitchRadPerSecond * dt);
        camera_.pan(intent.panRightFractionPerSecond *
                        camera_.distanceAu() * dt,
                    intent.panUpFractionPerSecond *
                        camera_.distanceAu() * dt);
        if (intent.zoomLogPerSecond != 0.0) {
            camera_.zoom(std::exp(intent.zoomLogPerSecond * dt));
        }
    }
    for (const gamepad::Action action :
         gamepadActions_.poll(state, nowSeconds)) {
        std::fprintf(stderr, "[gamepad] action %s\n",
                     gamepad::actionName(action));
        handleGamepadAction(action);
    }
}

void MainWindow::followSelectedBody() {
    const int body = panel_->selectedBodyIndex();
    if (body < 0 ||
        body >= static_cast<int>(simulator_.bodies().size())) {
        return;
    }
    if (camera_.mode() != CameraMode::Follow) {
        // The cameraModeChanged handler frames and aims.
        panel_->setCameraModeIndex(1);
    } else {
        camera_.resetPan();
        camera_.setDistanceAu(framingDistanceAu(body));
        aimCameraSunward(camera_, simulator_.bodies()[body],
                         simulator_.bodies().front());
    }
    statusBar()->showMessage(
        tr("Following %1")
            .arg(QString::fromStdString(
                simulator_.bodies()[body].name)),
        3000);
}

void MainWindow::cycleBody(int direction) {
    const auto& bodies = simulator_.bodies();
    const int count = static_cast<int>(bodies.size());
    if (count == 0) return;
    int index = panel_->selectedBodyIndex();
    for (int step = 0; step < count; ++step) {
        index = (index + direction + count) % count;
        if (showMoons_ || !bodies[index].isMoon) break;
    }
    panel_->setSelectedBody(index);
    if (camera_.mode() == CameraMode::Follow) {
        followSelectedBody();
    } else {
        statusBar()->showMessage(
            tr("Selected %1 (A to follow)")
                .arg(QString::fromStdString(bodies[index].name)),
            3000);
    }
    updateLabels(true);
}

void MainWindow::openMenu(int index) {
    const QList<QAction*> top = menuBar()->actions();
    if (top.isEmpty()) return;
    index = ((index % top.size()) + top.size()) % top.size();
    QMenu* menu = top[index]->menu();
    if (menu == nullptr) return;
    if (menuIsOpen() && openMenuIndex_ != index) {
        if (QMenu* current = top[openMenuIndex_]->menu())
            current->close();
    }
    openMenuIndex_ = index;
    const QRect geometry = menuBar()->actionGeometry(top[index]);
    menu->popup(menuBar()->mapToGlobal(
        QPoint(geometry.x(), menuBar()->height())));
    // Highlight the first usable entry.
    for (QAction* action : menu->actions()) {
        if (!action->isSeparator() && action->isEnabled()) {
            menu->setActiveAction(action);
            break;
        }
    }
}

void MainWindow::closeMenu() {
    const QList<QAction*> top = menuBar()->actions();
    if (menuIsOpen() && openMenuIndex_ < top.size()) {
        if (QMenu* menu = top[openMenuIndex_]->menu()) menu->close();
    }
    openMenuIndex_ = -1;
}

void MainWindow::moveMenuHighlight(int direction) {
    const QList<QAction*> top = menuBar()->actions();
    if (!menuIsOpen() || openMenuIndex_ >= top.size()) return;
    QMenu* menu = top[openMenuIndex_]->menu();
    if (menu == nullptr) return;
    const QList<QAction*> actions = menu->actions();
    if (actions.isEmpty()) return;
    int index = static_cast<int>(actions.indexOf(menu->activeAction()));
    for (int step = 0; step < actions.size(); ++step) {
        index = ((index + direction) % actions.size() +
                 actions.size()) %
                actions.size();
        QAction* candidate = actions[index];
        if (!candidate->isSeparator() && candidate->isEnabled()) {
            menu->setActiveAction(candidate);
            return;
        }
    }
}

void MainWindow::activateMenuHighlight() {
    const QList<QAction*> top = menuBar()->actions();
    if (!menuIsOpen() || openMenuIndex_ >= top.size()) return;
    QMenu* menu = top[openMenuIndex_]->menu();
    QAction* action = menu != nullptr ? menu->activeAction() : nullptr;
    closeMenu();
    // Submenus (MSAA) open instead of triggering.
    if (action != nullptr && action->menu() != nullptr) {
        action->menu()->popup(
            menuBar()->mapToGlobal(QPoint(0, menuBar()->height())));
        return;
    }
    if (action != nullptr && action->isEnabled()) action->trigger();
}

void MainWindow::handleGamepadAction(gamepad::Action action) {
    using gamepad::Action;
    if (menuIsOpen()) {
        switch (action) {
            case Action::MenuUp: moveMenuHighlight(-1); return;
            case Action::MenuDown: moveMenuHighlight(1); return;
            case Action::MenuLeft: openMenu(openMenuIndex_ - 1); return;
            case Action::MenuRight: openMenu(openMenuIndex_ + 1); return;
            case Action::Follow: activateMenuHighlight(); return;
            case Action::Back: closeMenu(); return;
            default: return;  // other buttons inert in menus
        }
    }
    switch (action) {
        case Action::Follow:
            followSelectedBody();
            break;
        case Action::Back:
            panel_->setCameraModeIndex(0);  // Orbit (resets pan)
            camera_.resetPan();
            camera_.setDistanceAu(14.0);
            statusBar()->showMessage(tr("Orbiting the Sun"), 3000);
            break;
        case Action::ToggleMoons:
            if (showMoonsAction_ != nullptr) showMoonsAction_->toggle();
            statusBar()->showMessage(
                showMoons_ ? tr("Moons shown") : tr("Moons hidden"),
                3000);
            break;
        case Action::ToggleTrails:
            if (showTrailsAction_ != nullptr)
                showTrailsAction_->toggle();
            statusBar()->showMessage(
                showTrails_ ? tr("Orbit trails shown")
                            : tr("Orbit trails hidden"),
                3000);
            break;
        case Action::PreviousBody:
            cycleBody(-1);
            break;
        case Action::NextBody:
            cycleBody(1);
            break;
        case Action::PauseResume:
            panel_->setPlaying(!panel_->isPlaying());
            statusBar()->showMessage(
                panel_->isPlaying() ? tr("Playing") : tr("Paused"),
                3000);
            break;
        case Action::CycleCameraMode: {
            const int next = (panel_->cameraModeIndex() + 1) % 3;
            panel_->setCameraModeIndex(next);
            statusBar()->showMessage(
                next == 1   ? tr("Camera: follow body")
                : next == 2 ? tr("Camera: top-down")
                            : tr("Camera: orbit"),
                3000);
            break;
        }
        case Action::ResetZoom:
            onZoomReset();
            break;
        case Action::ResetPan:
            camera_.resetPan();
            break;
        case Action::MenuDown:
        case Action::MenuRight:
            openMenu(0);
            break;
        case Action::MenuUp:
            openMenu(0);
            moveMenuHighlight(-1);
            break;
        case Action::MenuLeft:
            openMenu(static_cast<int>(menuBar()->actions().size()) - 1);
            break;
    }
}

void MainWindow::onZoomIn() { camera_.zoom(1.4); }
void MainWindow::onZoomOut() { camera_.zoom(1.0 / 1.4); }
void MainWindow::onZoomReset() {
    if (camera_.mode() == CameraMode::Follow) {
        camera_.setDistanceAu(
            framingDistanceAu(panel_->selectedBodyIndex()));
    } else {
        camera_.setDistanceAu(14.0);
    }
}

bool MainWindow::saveCaptureFrame(const CaptureFrame& frame,
                                  const std::string& path) {
    if (frame.width == 0 || frame.height == 0 ||
        frame.rgba.size() <
            static_cast<std::size_t>(frame.width) * frame.height * 4) {
        return false;
    }
    QImage image(frame.rgba.data(), static_cast<int>(frame.width),
                 static_cast<int>(frame.height),
                 static_cast<int>(frame.width) * 4,
                 QImage::Format_RGBA8888);
    // QImage does not own the buffer; save() reads it synchronously.
    return image.save(QString::fromStdString(path));
}

void MainWindow::onScreenshot() {
    const QString pictures =
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save Screenshot"),
        pictures + "/solar-screenshot.png",
        tr("PNG image (*.png);;PPM image (*.ppm)"));
    if (!path.isEmpty()) pendingScreenshotPath_ = path.toStdString();
}

void MainWindow::onToggleRecording() {
    if (recording_) {
        finishRecording();
        return;
    }
    const QString videos =
        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Record Video"), videos + "/solar-video.mp4",
        tr("MP4 video (*.mp4)"));
    if (!path.isEmpty()) startRecording(path.toStdString());
}

void MainWindow::startRecording(const std::string& outputPath) {
    recordOutputPath_ = outputPath;
    recordFramesDir_ = outputPath + "_frames";
    QDir dir(QString::fromStdString(recordFramesDir_));
    if (!dir.exists() && !dir.mkpath(".")) {
        statusBar()->showMessage(
            tr("Could not create recording folder %1")
                .arg(QString::fromStdString(recordFramesDir_)),
            8000);
        return;
    }
    recordFrameCount_ = 0;
    recording_ = true;
    if (recordAction_ != nullptr) {
        recordAction_->setText(tr("Stop &Video Recording"));
    }
    statusBar()->showMessage(tr("Recording video..."), 0);
}

bool MainWindow::finishRecording() {
    recording_ = false;
    if (recordAction_ != nullptr) {
        recordAction_->setText(tr("Start &Video Recording..."));
    }
    // Encode with ffmpeg when available; otherwise keep the PNG
    // frame sequence and say so plainly (never fake a video file).
    const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    bool encoded = false;
    if (!ffmpeg.isEmpty() && recordFrameCount_ > 0) {
        QProcess process;
        process.start(ffmpeg,
                      {"-y", "-framerate", QString::number(recordFps_),
                       "-i",
                       QString::fromStdString(recordFramesDir_) +
                           "/frame_%05d.png",
                       "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2",
                       "-c:v", "libx264", "-pix_fmt", "yuv420p",
                       "-movflags", "+faststart",
                       QString::fromStdString(recordOutputPath_)});
        encoded = process.waitForFinished(120000) &&
                  process.exitStatus() == QProcess::NormalExit &&
                  process.exitCode() == 0;
    }
    if (encoded) {
        QDir(QString::fromStdString(recordFramesDir_)).removeRecursively();
        statusBar()->showMessage(
            tr("Video saved to %1 (%2 frames)")
                .arg(QString::fromStdString(recordOutputPath_))
                .arg(recordFrameCount_),
            8000);
    } else {
        statusBar()->showMessage(
            tr("ffmpeg unavailable or failed; %1 PNG frames kept in %2")
                .arg(recordFrameCount_)
                .arg(QString::fromStdString(recordFramesDir_)),
            12000);
    }
    return encoded;
}
