cmake_minimum_required(VERSION 3.16)
project(SolarSystemSimulator LANGUAGES CXX)

# Project version
set(PROJECT_VERSION "1.0.0")

# Find required packages
find_package(Qt6 REQUIRED COMPONENTS Widgets OpenGLWidgets)
find_package(Vulkan REQUIRED)

# Enable C++20
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Source files
set(SOURCES
    src/main.cpp
    src/physics/nbody.cpp
    src/physics/planet.cpp
    src/rendering/vulkan_renderer.cpp
    src/rendering/camera.cpp
    src/gui/main_window.cpp
    src/gui/control_panel.cpp
    src/data/planetary_data.cpp
    src/utils/vector3d.cpp
    src/utils/matrix4x4.cpp
)

# Header files
set(HEADERS
    src/physics/nbody.h
    src/physics/planet.h
    src/rendering/vulkan_renderer.h
    src/rendering/camera.h
    src/gui/main_window.h
    src/gui/control_panel.h
    src/data/planetary_data.h
    src/utils/vector3d.h
    src/utils/matrix4x4.h
)

# Include directories
include_directories(src)

# Add executable
add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS})

# Link libraries
target_link_libraries(${PROJECT_NAME}
    Qt6::Widgets
    Qt6::OpenGLWidgets
    Vulkan::Vulkan
    ${CMAKE_DL_LIBS}
)

# Platform-specific settings
if(WIN32)
    target_link_libraries(${PROJECT_NAME} vulkan-1)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(${PROJECT_NAME} X11)
endif()

# Output directory
set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# Install target
install(TARGETS ${PROJECT_NAME} DESTINATION bin)
