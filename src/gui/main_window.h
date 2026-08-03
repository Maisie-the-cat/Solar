#pragma once

#include "../physics/nbody.h"
#include "../rendering/camera.h"
#include <QMainWindow>
#include <QTimer>
#include <memory>

QT_BEGIN_NAMESPACE
class QVulkanInstance;
class QWidget;
QT_END_NAMESPACE

class ControlPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT
    
public:
    MainWindow(QWidget* parent = nullptr);
    ~MainWindow();
    
    // Initialize the simulation
    void initializeSimulation();
    
    // Start the simulation loop
    void startSimulation();
    
    // Stop the simulation loop
    void stopSimulation();
    
    // Update the simulation
    void updateSimulation();
    
    // Render the current frame
    void renderFrame();
    
    // Handle key press events
    void keyPressEvent(QKeyEvent* event) override;
    
    // Handle key release events
    void keyReleaseEvent(QKeyEvent* event) override;
    
    // Handle mouse move events
    void mouseMoveEvent(QMouseEvent* event) override;
    
    // Handle mouse press events
    void mousePressEvent(QMouseEvent* event) override;
    
    // Handle mouse release events
    void mouseReleaseEvent(QMouseEvent* event) override;
    
    // Handle wheel events
    void wheelEvent(QWheelEvent* event) override;
    
    // Handle resize events
    void resizeEvent(QResizeEvent* event) override;
    
    // Get the simulation
    NBodySimulator& getSimulator();
    
    // Get the camera
    Camera& getCamera();
    
private slots:
    // Simulation control slots
    void onPlayPauseToggled(bool checked);
    void onResetClicked();
    void onTimeScaleChanged(double value);
    void onCameraModeChanged(int index);
    void onPlanetSelected(int index);
    void onSimulationSpeedChanged(int value);
    
    // Update UI with simulation data
    void updateSimulationStats();
    
    // Timer for simulation updates
    void simulationTimerTimeout();
    
private:
    // Simulation components
    std::unique_ptr<NBodySimulator> simulator;
    std::unique_ptr<Camera> camera;
    
    // UI components
    ControlPanel* controlPanel;
    QWidget* vulkanWidget;
    
    // Simulation control
    bool isRunning;
    bool isPaused;
    double timeScale;
    
    // Input state
    bool keys[256]; // Key states
    bool mouseButtons[3]; // Mouse button states
    int lastMouseX, lastMouseY;
    
    // Timer for simulation updates
    QTimer* simulationTimer;
    
    // Last frame time
    QElapsedTimer frameTimer;
    
    // Initialize UI
    void initializeUI();
    
    // Initialize Vulkan
    void initializeVulkan();
    
    // Handle camera movement from input
    void handleCameraInput(double dt);
    
    // Update camera based on current mode
    void updateCamera(double dt);
};
