cmake_minimum_required(VERSION 3.16)
project(SolarSystemSimulator VERSION 2.0.0 LANGUAGES CXX)

# Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#
# Build modes:
#   Headless console + tests (no dependencies):
#     cmake -S . -B build -DWITH_QT_GUI=OFF -DWITH_VULKAN=OFF
#   Full GUI with Vulkan renderer (needs Qt 6 Widgets + Vulkan):
#     cmake -S . -B build -DWITH_QT_GUI=ON -DWITH_VULKAN=ON
#
# Requested features are never silently dropped: if you ask for the
# GUI or Vulkan and the dependency is missing, configuration fails
# with an explanation instead of quietly building something else.

option(WITH_QT_GUI "Build the Qt 6 GUI" ON)
option(WITH_VULKAN "Build the Vulkan renderer (requires WITH_QT_GUI)" ON)
option(WITH_METAL "Build the Apple Metal renderer backend (macOS only, UNVERIFIED)" OFF)
option(BUILD_TESTS "Build the physics test suite" ON)
option(ENABLE_SANITIZERS "Build with AddressSanitizer + UBSan" OFF)

if(WITH_METAL AND NOT APPLE)
    message(FATAL_ERROR
        "WITH_METAL requires macOS (Apple Metal). The backend in "
        "src/rendering/metal/ is UNVERIFIED: it was written without "
        "an Apple SDK and has never been compiled or run.")
endif()

if(WITH_VULKAN AND NOT WITH_QT_GUI)
    message(FATAL_ERROR
        "WITH_VULKAN requires WITH_QT_GUI (Qt provides the window and "
        "Vulkan surface). Use -DWITH_QT_GUI=ON or -DWITH_VULKAN=OFF.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_library(solar_core
    src/data/moon_data.cpp
    src/data/planetary_data.cpp
    src/input/gamepad_state.cpp
    src/physics/nbody.cpp
    src/physics/planet.cpp
    src/rendering/camera.cpp
    src/utils/matrix4x4.cpp
)
target_include_directories(solar_core PUBLIC src)
if(MSVC)
    target_compile_options(solar_core PRIVATE /W4)
else()
    target_compile_options(solar_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(ENABLE_SANITIZERS)
    target_compile_options(solar_core PUBLIC
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(solar_core PUBLIC
        -fsanitize=address,undefined)
endif()

if(WITH_QT_GUI)
    set(CMAKE_AUTOMOC ON)
endif()

add_executable(${PROJECT_NAME} src/main.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE solar_core)
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4)
else()
    target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic)
endif()
set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(WITH_QT_GUI)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    # Native gamepad input: Linux evdev read directly (no Steam
    # Input, SDL or Qt Gamepad -- Qt 6 removed that module). The
    # backend compiles to a "no gamepad" stub off Linux, and the
    # headless/console build needs none of it.
    target_sources(${PROJECT_NAME} PRIVATE
        src/gui/control_panel.cpp
        src/gui/main_window.cpp
        src/input/evdev_gamepad.cpp
    )
    target_compile_definitions(${PROJECT_NAME} PRIVATE WITH_QT_GUI)
    target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::Widgets)
endif()

if(WITH_VULKAN)
    find_package(Vulkan REQUIRED)
    target_sources(${PROJECT_NAME} PRIVATE
        src/gui/vulkan_window.cpp
        src/rendering/vulkan_renderer.cpp
    )
    target_compile_definitions(${PROJECT_NAME} PRIVATE WITH_VULKAN)
    target_link_libraries(${PROJECT_NAME} PRIVATE Vulkan::Vulkan)
endif()

if(WITH_METAL)
    # UNVERIFIED backend: compiled only on macOS at explicit
    # request. Objective-C++ with ARC; links the system
    # Metal/QuartzCore/Cocoa frameworks. Not yet selectable in
    # the GUI (see src/rendering/metal/README-metal.md).
    enable_language(OBJCXX)
    target_sources(${PROJECT_NAME} PRIVATE
        src/rendering/metal/metal_renderer.mm)
    set_source_files_properties(src/rendering/metal/metal_renderer.mm
        PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_compile_definitions(${PROJECT_NAME} PRIVATE WITH_METAL)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        "-framework Metal" "-framework QuartzCore" "-framework Cocoa")
endif()

if(BUILD_TESTS)
    enable_testing()
    add_executable(physics_tests tests/physics_tests.cpp)
    target_link_libraries(physics_tests PRIVATE solar_core)
    if(NOT MSVC)
        target_compile_options(physics_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    set_target_properties(physics_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    add_test(NAME physics_tests COMMAND physics_tests)

    # Gamepad mapping/deadzone/edge/repeat/hotplug-selection tests
    # plus (on Linux) a synthetic evdev FIFO driven through the
    # real backend. No controller hardware needed.
    add_executable(gamepad_tests
        tests/gamepad_tests.cpp
        src/input/evdev_gamepad.cpp
    )
    target_link_libraries(gamepad_tests PRIVATE solar_core)
    if(NOT MSVC)
        target_compile_options(gamepad_tests PRIVATE
            -Wall -Wextra -Wpedantic)
    endif()
    set_target_properties(gamepad_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    add_test(NAME gamepad_tests COMMAND gamepad_tests)
endif()

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
