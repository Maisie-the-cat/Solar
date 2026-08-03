cmake_minimum_required(VERSION 3.16)
project(SolarSystemSimulator LANGUAGES CXX)

# Project version
set(PROJECT_VERSION "1.0.0")

# Optional: Find Qt6 for GUI (can be disabled)
option(WITH_QT_GUI "Build with Qt GUI" ON)

if(WITH_QT_GUI)
    find_package(Qt6 QUIET COMPONENTS Widgets OpenGLWidgets)
    if(NOT Qt6_FOUND)
        message(WARNING "Qt6 not found, building without GUI. Use -DWITH_QT_GUI=OFF to disable this warning.")
        set(WITH_QT_GUI OFF)
    endif()
endif()

# Optional: Find Vulkan for rendering (can be disabled)
option(WITH_VULKAN "Build with Vulkan rendering" ON)

if(WITH_VULKAN)
    find_package(Vulkan QUIET)
    if(NOT Vulkan_FOUND)
        message(WARNING "Vulkan not found, building without Vulkan. Use -DWITH_VULKAN=OFF to disable this warning.")
        set(WITH_VULKAN OFF)
    endif()
endif()

# Enable C++20
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Source files
set(SOURCES
    src/main.cpp
    src/physics/nbody.cpp
    src/physics/planet.cpp
    src/data/planetary_data.cpp
    src/utils/vector3d.cpp
    src/utils/matrix4x4.cpp
)

# Header files
set(HEADERS
    src/physics/nbody.h
    src/physics/planet.h
    src/data/planetary_data.h
    src/utils/vector3d.h
    src/utils/matrix4x4.h
)

# Add GUI sources if Qt6 is available
if(WITH_QT_GUI AND Qt6_FOUND)
    list(APPEND SOURCES
        src/gui/main_window.cpp
        src/gui/control_panel.cpp
    )
    list(APPEND HEADERS
        src/gui/main_window.h
        src/gui/control_panel.h
    )
endif()

# Add Vulkan sources if Vulkan is available
if(WITH_VULKAN AND Vulkan_FOUND)
    list(APPEND SOURCES
        src/rendering/vulkan_renderer.cpp
        src/rendering/camera.cpp
    )
    list(APPEND HEADERS
        src/rendering/vulkan_renderer.h
        src/rendering/camera.h
    )
endif()

# Include directories
include_directories(src)

# Add executable
add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS})

# Link libraries
if(WITH_QT_GUI AND Qt6_FOUND)
    target_link_libraries(${PROJECT_NAME}
        Qt6::Widgets
        Qt6::OpenGLWidgets
    )
endif()

if(WITH_VULKAN AND Vulkan_FOUND)
    target_link_libraries(${PROJECT_NAME}
        Vulkan::Vulkan
    )
endif()

# Always link standard libraries
target_link_libraries(${PROJECT_NAME}
    ${CMAKE_DL_LIBS}
)

# Platform-specific settings
if(WIN32)
    if(WITH_VULKAN AND Vulkan_FOUND)
        target_link_libraries(${PROJECT_NAME} vulkan-1)
    endif()
elseif(UNIX AND NOT APPLE)
    # Only link X11 if we're using Vulkan
    if(WITH_VULKAN AND Vulkan_FOUND)
        find_package(X11 QUIET)
        if(X11_FOUND)
            target_link_libraries(${PROJECT_NAME} X11)
        endif()
    endif()
endif()

# Output directory
set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# Install target
install(TARGETS ${PROJECT_NAME} DESTINATION bin)
