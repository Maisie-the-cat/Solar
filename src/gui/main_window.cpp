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

#include <QApplication>
#include <QEvent>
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
constexpr std::size_t kMaxTrailPoints = 720;
constexpr double kTrailIntervalDays = 1.0;
// Ring axial tilts (degrees, display only): Saturn 26.7, Uranus 97.8.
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
    simulator_.initializeSolarSystem(epoch);
    trails_.assign(simulator_.bodies().size(), {});
    camera_.setDistanceAu(options_.cameraDistanceAu);

    auto* central = new QWidget(this);
    auto* layout = new QHBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);

    std::string vulkanError;
#ifdef WITH_VULKAN
    vulkanWindow_ = new VulkanWindow();
    vulkanError = vulkanWindow_->initialise(options_.validationLayers);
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
    for (const Planet& b : simulator_.bodies()) names.push_back(b.name);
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
                const Planet& b = simulator_.bodies()[i];
                if (options_.cameraDistanceAu >= 14.0) {
                    camera_.setDistanceAu(
                        std::max(0.05, visualRadiusAu(b.radiusKm,
                                                      b.emissive) * 12.0));
                }
            }
        }
    }
    layout->addWidget(panel_);
    setCentralWidget(central);

    connect(panel_, &ControlPanel::resetClicked, this,
            &MainWindow::onReset);
    connect(panel_, &ControlPanel::cameraModeChanged, this,
            [this](int index) {
                camera_.setMode(index == 1   ? CameraMode::Follow
                                : index == 2 ? CameraMode::TopDown
                                             : CameraMode::Orbit);
                if (index == 1) {
                    const int body = panel_->selectedBodyIndex();
                    if (body >= 0 &&
                        body < static_cast<int>(simulator_.bodies().size())) {
                        const Planet& b = simulator_.bodies()[body];
                        camera_.setDistanceAu(
                            std::max(0.05, visualRadiusAu(
                                               b.radiusKm, b.emissive) *
                                               12.0));
                    }
                }
            });
    connect(panel_, &ControlPanel::bodySelected, this, [this](int) {
        updateLabels(true);
    });

    updateTrails();
    updateLabels(true);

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
    if (std::abs(simDay - lastTrailSimDay_) < kTrailIntervalDays &&
        lastTrailSimDay_ > -1e29) {
        return;
    }
    lastTrailSimDay_ = simDay;
    const auto& bodies = simulator_.bodies();
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        trails_[i].push_back(Camera::toSceneAu(bodies[i].position));
        while (trails_[i].size() > kMaxTrailPoints) trails_[i].pop_front();
    }
}

void MainWindow::buildScene(std::vector<RenderBody>& bodies,
                            std::vector<RenderTrail>& trails) {
    bodies.clear();
    trails.clear();
    const auto& simBodies = simulator_.bodies();
    for (std::size_t i = 0; i < simBodies.size(); ++i) {
        const Planet& b = simBodies[i];
        RenderBody rb;
        rb.scenePosAu = Camera::toSceneAu(b.position);
        rb.visualRadiusAu =
            visualRadiusAu(b.radiusKm, b.emissive);
        rb.color = b.color;
        rb.emissive = b.emissive;
        rb.hasRings = b.hasRings;
        rb.ringTiltDegrees = ringTiltFor(b.name);
        rb.ringOpacity = (b.name == "Uranus") ? 0.35 : 0.85;
        bodies.push_back(rb);

        if (!b.emissive && trails_[i].size() >= 2) {
            RenderTrail trail;
            trail.pointsAu.assign(trails_[i].begin(), trails_[i].end());
            trail.color = b.color;
            trails.push_back(std::move(trail));
        }
    }
}

void MainWindow::updateLabels(bool force) {
    const double realSeconds = frameClock_.elapsed() / 1000.0;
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
        std::snprintf(buffer, sizeof(buffer),
                      "%s\nDistance from Sun: %.4f AU\n"
                      "Orbital speed: %.2f km/s\n"
                      "Mass: %.4e kg\nMean radius: %.0f km",
                      b.name.c_str(), distAu, speedKmS, b.mass, b.radiusKm);
        panel_->setBodyInfoText(buffer);
    }
}

void MainWindow::onTick() {
    const double realDt = frameClock_.restart() / 1000.0;
    if (panel_->isPlaying()) {
        const double simDays = realDt * panel_->daysPerSecond();
        // Cap one tick at 30 simulated days so a stalled frame
        // cannot trigger a huge catch-up burst.
        const double capped = std::min(simDays, 30.0);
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
    std::string capturePath;
    if (options_.captureAfterFrames > 0 &&
        frameCount_ >= options_.captureAfterFrames) {
        capturePath = options_.capturePath;
    }
    try {
#ifdef WITH_VULKAN
        if (vulkanWindow_ != nullptr) {
            vulkanWindow_->renderFrame(camera_, renderBodies, renderTrails,
                                       capturePath);
        } else if (!capturePath.empty()) {
            throw std::runtime_error("capture requested but Vulkan "
                                     "renderer is unavailable");
        }
#else
        if (!capturePath.empty()) {
            throw std::runtime_error("capture requested but this build "
                                     "has no Vulkan renderer");
        }
#endif
    } catch (const std::exception& e) {
        timer_->stop();
        panel_->setDeviceText(std::string("Renderer error: ") + e.what());
        if (!capturePath.empty()) QApplication::exit(2);
        return;
    }
    updateLabels(false);

    if (!capturePath.empty()) {
        QApplication::quit();
    }
}

void MainWindow::onReset() {
    simulator_.reset();
    for (auto& trail : trails_) trail.clear();
    lastTrailSimDay_ = -1e30;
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
    } else {
        QMainWindow::keyPressEvent(event);
    }
}
