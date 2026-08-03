#include "physics/nbody.h"
#include "data/planetary_data.h"
#include <iostream>
#include <iomanip>
#include <chrono>
#include <thread>

// Simple console-based simulation for testing without Qt
void runConsoleSimulation() {
    std::cout << "Solar System Simulator v1.0.0" << std::endl;
    std::cout << "================================" << std::endl;
    std::cout << "Using NASA JPL Horizons and planetary fact sheet data" << std::endl;
    std::cout << std::endl;
    
    // Initialize simulation
    NBodySimulator simulator;
    simulator.initializeSolarSystem();
    
    std::cout << "Simulation initialized with " 
              << simulator.getPlanets().size() << " celestial bodies" << std::endl;
    std::cout << std::endl;
    
    // Display initial positions
    std::cout << "Initial positions (in AU):" << std::endl;
    const auto& planets = simulator.getPlanets();
    for (const auto& planet : planets) {
        double x = planet->position.x / PlanetaryData::AU;
        double y = planet->position.y / PlanetaryData::AU;
        double z = planet->position.z / PlanetaryData::AU;
        std::cout << "  " << std::left << std::setw(10) << planet->name 
                  << " : (" << std::fixed << std::setprecision(4) 
                  << x << ", " << y << ", " << z << ") AU" << std::endl;
    }
    std::cout << std::endl;
    
    // Run simulation for a few steps
    std::cout << "Running simulation for 10 days..." << std::endl;
    double dt = 86400.0; // 1 day in seconds
    int steps = 10;
    
    for (int i = 0; i < steps; ++i) {
        simulator.update(dt);
        
        // Display progress
        std::cout << "Day " << (i + 1) << ":" << std::endl;
        for (const auto& planet : planets) {
            double x = planet->position.x / PlanetaryData::AU;
            double y = planet->position.y / PlanetaryData::AU;
            double z = planet->position.z / PlanetaryData::AU;
            double distance = sqrt(x*x + y*y + z*z);
            std::cout << "  " << std::left << std::setw(10) << planet->name 
                      << " : (" << std::fixed << std::setprecision(4) 
                      << x << ", " << y << ", " << z << ") AU, " 
                      << "Distance: " << distance << " AU" << std::endl;
        }
        std::cout << std::endl;
    }
    
    // Display final statistics
    double totalEnergy = simulator.calculateTotalEnergy();
    Vector3D totalMomentum = simulator.calculateTotalMomentum();
    
    std::cout << "Final Statistics:" << std::endl;
    std::cout << "  Total Energy: " << std::scientific << totalEnergy << " J" << std::endl;
    std::cout << "  Total Momentum: " << std::scientific << totalMomentum.magnitude() << " kg·m/s" << std::endl;
    std::cout << std::endl;
    
    std::cout << "Simulation completed successfully!" << std::endl;
    std::cout << "For full GUI experience, build with Qt6 and Vulkan support." << std::endl;
}

// Qt-based main function (used when Qt is available)
#ifdef WITH_QT_GUI
#include "gui/main_window.h"
#include <QApplication>
#include <QSurfaceFormat>

int main(int argc, char *argv[]) {
    // Set up Qt application
    QApplication app(argc, argv);
    
    // Set application information
    app.setApplicationName("Solar System Simulator");
    app.setApplicationVersion("1.0.0");
    app.setOrganizationName("NASA Data Project");
    
    // Set up Vulkan surface format
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::VulkanSurface);
    format.setProfile(QSurfaceFormat::NoProfile);
    QSurfaceFormat::setDefaultFormat(format);
    
    try {
        // Create and show main window
        MainWindow window;
        window.show();
        
        std::cout << "Solar System Simulator started" << std::endl;
        std::cout << "Using NASA JPL Horizons and planetary fact sheet data" << std::endl;
        std::cout << "Controls:" << std::endl;
        std::cout << "  SPACE: Play/Pause simulation" << std::endl;
        std::cout << "  R: Reset simulation" << std::endl;
        std::cout << "  W/A/S/D: Move camera (Free mode)" << std::endl;
        std::cout << "  Q/E: Move up/down (Free mode)" << std::endl;
        std::cout << "  Mouse: Rotate camera (Free mode)" << std::endl;
        std::cout << "  Wheel: Zoom (Free mode)" << std::endl;
        
        // Run application
        return app.exec();
        
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
}
#else
// Console-only main function
int main() {
    try {
        runConsoleSimulation();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
}
#endif
