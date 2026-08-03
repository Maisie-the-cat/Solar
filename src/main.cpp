#include "gui/main_window.h"
#include <QApplication>
#include <QSurfaceFormat>
#include <iostream>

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
