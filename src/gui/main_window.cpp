#include "main_window.h"
#include "control_panel.h"
#include "../data/planetary_data.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QTimer>
#include <QElapsedTimer>
#include <QMessageBox>
#include <iostream>

MainWindow::MainWindow(QWidget* parent) 
    : QMainWindow(parent), isRunning(false), isPaused(false), timeScale(1.0) {
    
    // Initialize input state
    for (int i = 0; i < 256; ++i) keys[i] = false;
    for (int i = 0; i < 3; ++i) mouseButtons[i] = false;
    lastMouseX = 0;
    lastMouseY = 0;
    
    // Initialize components
    simulator = std::make_unique<NBodySimulator>();
    camera = std::make_unique<Camera>();
    
    // Initialize UI
    initializeUI();
    
    // Initialize simulation
    initializeSimulation();
    
    // Set window properties
    setWindowTitle("Solar System Simulator - NASA Data");
    resize(1280, 720);
    
    // Start simulation
    startSimulation();
}

MainWindow::~MainWindow() {
    stopSimulation();
}

void MainWindow::initializeUI() {
    // Create central widget
    QWidget* centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);
    
    // Create main layout
    QHBoxLayout* mainLayout = new QHBoxLayout(centralWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);
    
    // Create control panel
    controlPanel = new ControlPanel(this);
    controlPanel->setFixedWidth(250);
    
    // Create Vulkan widget (placeholder for now)
    vulkanWidget = new QWidget(this);
    vulkanWidget->setStyleSheet("background-color: black;");
    
    // Add widgets to layout
    mainLayout->addWidget(controlPanel);
    mainLayout->addWidget(vulkanWidget, 1); // Vulkan widget takes remaining space
    
    // Connect control panel signals
    connect(controlPanel, &ControlPanel::playPauseToggled, this, &MainWindow::onPlayPauseToggled);
    connect(controlPanel, &ControlPanel::resetClicked, this, &MainWindow::onResetClicked);
    connect(controlPanel, &ControlPanel::timeScaleChanged, this, &MainWindow::onTimeScaleChanged);
    connect(controlPanel, &ControlPanel::cameraModeChanged, this, &MainWindow::onCameraModeChanged);
    connect(controlPanel, &ControlPanel::planetSelected, this, &MainWindow::onPlanetSelected);
    connect(controlPanel, &ControlPanel::simulationSpeedChanged, this, &MainWindow::onSimulationSpeedChanged);
    
    // Create simulation timer
    simulationTimer = new QTimer(this);
    connect(simulationTimer, &QTimer::timeout, this, &MainWindow::simulationTimerTimeout);
    
    // Start frame timer
    frameTimer.start();
}

void MainWindow::initializeSimulation() {
    try {
        // Initialize with NASA data
        simulator->initializeSolarSystem();
        
        // Set initial camera mode
        camera->setMode(CameraMode::TOP_DOWN);
        
        // Update control panel with planet list
        const auto& planetNames = PlanetaryData::getPlanetNames();
        controlPanel->setPlanetList(planetNames);
        
        // Set initial planet selection
        if (!planetNames.empty()) {
            controlPanel->setSelectedPlanet(0); // Earth
        }
        
        std::cout << "Simulation initialized with NASA planetary data" << std::endl;
        
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Initialization Error", 
                            QString("Failed to initialize simulation: ") + e.what());
    }
}

void MainWindow::startSimulation() {
    if (!isRunning) {
        simulationTimer->start(16); // ~60 FPS
        isRunning = true;
        std::cout << "Simulation started" << std::endl;
    }
}

void MainWindow::stopSimulation() {
    if (isRunning) {
        simulationTimer->stop();
        isRunning = false;
        std::cout << "Simulation stopped" << std::endl;
    }
}

void MainWindow::updateSimulation() {
    if (isPaused) return;
    
    // Get time since last frame
    qint64 elapsed = frameTimer.nsecsElapsed() / 1000000.0; // Convert to milliseconds
    frameTimer.restart();
    double dt = elapsed / 1000.0; // Convert to seconds
    
    // Update simulation
    simulator->update(dt);
    
    // Handle camera input
    handleCameraInput(dt);
    
    // Update camera
    updateCamera(dt);
    
    // Update UI statistics
    updateSimulationStats();
}

void MainWindow::renderFrame() {
    // This would render the current frame using Vulkan
    // For now, we'll just update the display
    
    // In a real implementation, this would:
    // 1. Update uniform buffers with camera and planet data
    // 2. Submit draw commands to Vulkan
    // 3. Present the frame
    
    // For now, we'll just force a repaint
    vulkanWidget->update();
}

void MainWindow::simulationTimerTimeout() {
    updateSimulation();
    renderFrame();
}

void MainWindow::handleCameraInput(double dt) {
    if (camera->getMode() != CameraMode::FREE) return;
    
    // Movement speed
    double moveSpeed = 100000000.0 * dt; // 10 million meters per second (adjustable)
    double rotateSpeed = 2.0 * dt; // degrees per millisecond
    
    // Handle keyboard movement
    if (keys['W'] || keys['w']) {
        camera->moveForward(moveSpeed);
    }
    if (keys['S'] || keys['s']) {
        camera->moveBackward(moveSpeed);
    }
    if (keys['A'] || keys['a']) {
        camera->moveLeft(moveSpeed);
    }
    if (keys['D'] || keys['d']) {
        camera->moveRight(moveSpeed);
    }
    if (keys['Q'] || keys['q']) {
        camera->moveDown(moveSpeed);
    }
    if (keys['E'] || keys['e']) {
        camera->moveUp(moveSpeed);
    }
    
    // Handle mouse rotation
    if (mouseButtons[0]) { // Left mouse button
        int dx = lastMouseX - width() / 2;
        int dy = lastMouseY - height() / 2;
        
        camera->rotateYaw(-dx * rotateSpeed);
        camera->rotatePitch(-dy * rotateSpeed);
        
        // Reset mouse to center (would need to be implemented properly)
        // This is a simplified version
    }
}

void MainWindow::updateCamera(double dt) {
    // Update camera based on current mode
    if (camera->getMode() == CameraMode::FOLLOW) {
        // Get the selected planet
        const auto& planetNames = PlanetaryData::getPlanetNames();
        int selectedIndex = controlPanel->getSelectedPlanetIndex();
        
        if (selectedIndex >= 0 && selectedIndex < static_cast<int>(planetNames.size())) {
            Planet* planet = simulator->getPlanet(planetNames[selectedIndex]);
            if (planet) {
                camera->setTarget(planet->position, planet->velocity);
            }
        }
    }
    
    camera->update(dt);
}

void MainWindow::updateSimulationStats() {
    // Update simulation statistics in the control panel
    double totalEnergy = simulator->calculateTotalEnergy();
    Vector3D totalMomentum = simulator->calculateTotalMomentum();
    
    controlPanel->setSimulationTime(frameTimer.nsecsElapsed() / 1000000000.0);
    controlPanel->setTotalEnergy(totalEnergy);
    controlPanel->setTotalMomentum(totalMomentum.magnitude());
    
    // Update planet positions
    const auto& planets = simulator->getPlanets();
    for (size_t i = 0; i < planets.size(); ++i) {
        if (i < controlPanel->getPlanetCount()) {
            controlPanel->setPlanetPosition(i, planets[i]->position);
        }
    }
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    if (event->key() < 256) {
        keys[event->key()] = true;
    }
    
    // Handle special keys
    switch (event->key()) {
        case Qt::Key_Space:
            onPlayPauseToggled(!isPaused);
            break;
        case Qt::Key_R:
            onResetClicked();
            break;
        case Qt::Key_Escape:
            close();
            break;
    }
    
    QMainWindow::keyPressEvent(event);
}

void MainWindow::keyReleaseEvent(QKeyEvent* event) {
    if (event->key() < 256) {
        keys[event->key()] = false;
    }
    
    QMainWindow::keyReleaseEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent* event) {
    lastMouseX = event->x();
    lastMouseY = event->y();
    
    QMainWindow::mouseMoveEvent(event);
}

void MainWindow::mousePressEvent(QMouseEvent* event) {
    if (event->button() < 3) {
        mouseButtons[event->button()] = true;
    }
    
    QMainWindow::mousePressEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() < 3) {
        mouseButtons[event->button()] = false;
    }
    
    QMainWindow::mouseReleaseEvent(event);
}

void MainWindow::wheelEvent(QWheelEvent* event) {
    // Handle zoom with mouse wheel
    if (camera->getMode() == CameraMode::FREE) {
        double zoomAmount = event->angleDelta().y() * 0.1;
        camera->moveForward(zoomAmount * 1000000.0);
    }
    
    QMainWindow::wheelEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    // Handle resize
    QMainWindow::resizeEvent(event);
    
    // Update camera aspect ratio
    if (vulkanWidget) {
        double aspect = static_cast<double>(vulkanWidget->width()) / vulkanWidget->height();
        camera->setAspectRatio(aspect);
    }
}

NBodySimulator& MainWindow::getSimulator() {
    return *simulator;
}

Camera& MainWindow::getCamera() {
    return *camera;
}

void MainWindow::onPlayPauseToggled(bool checked) {
    isPaused = !checked;
    controlPanel->setPlayPauseState(!isPaused);
}

void MainWindow::onResetClicked() {
    simulator->reset();
    camera->reset();
    frameTimer.restart();
    updateSimulationStats();
}

void MainWindow::onTimeScaleChanged(double value) {
    timeScale = value;
    simulator->setTimeScale(timeScale);
}

void MainWindow::onCameraModeChanged(int index) {
    CameraMode mode = static_cast<CameraMode>(index);
    camera->setMode(mode);
}

void MainWindow::onPlanetSelected(int index) {
    // When a planet is selected, switch to follow mode if not already
    if (camera->getMode() != CameraMode::FOLLOW) {
        camera->setMode(CameraMode::FOLLOW);
        controlPanel->setCameraMode(CameraMode::FOLLOW);
    }
    
    // Update camera target
    const auto& planetNames = PlanetaryData::getPlanetNames();
    if (index >= 0 && index < static_cast<int>(planetNames.size())) {
        Planet* planet = simulator->getPlanet(planetNames[index]);
        if (planet) {
            camera->setTarget(planet->position, planet->velocity);
        }
    }
}

void MainWindow::onSimulationSpeedChanged(int value) {
    // Map slider value (0-100) to time scale (0.1-10.0)
    double speed = 0.1 + (value / 100.0) * 9.9;
    simulator->setTimeScale(speed);
    controlPanel->setTimeScale(speed);
}
