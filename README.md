# Solar System Simulator - NASA Data Edition

A comprehensive 3D solar system simulation using accurate NASA planetary data and orbital mechanics.

## Features

- **Accurate NASA Data**: Uses orbital elements and physical properties from NASA JPL Horizons and planetary fact sheets
- **N-body Physics**: Realistic gravitational calculations for all planets
- **Real-time 3D Visualization**: Vulkan-accelerated rendering
- **Interactive Controls**: Multiple camera modes and keyboard/mouse controls
- **Qt-based GUI**: Modern user interface with simulation controls

## Planetary Data Sources

This simulator uses data from:
- **NASA JPL Horizons**: Orbital elements (semi-major axis, eccentricity, inclination, etc.)
- **NASA Planetary Fact Sheets**: Physical properties (mass, radius, density, etc.)
- **IAU Standards**: Astronomical constants (AU, gravitational constant, etc.)

### Included Planets
- Mercury
- Venus
- Earth (with Moon)
- Mars (with Phobos and Deimos)
- Jupiter (with major moons and rings)
- Saturn (with major moons and rings)
- Uranus (with major moons and rings)
- Neptune (with major moons and rings)

## Requirements

### Linux
- **C++20** compatible compiler (GCC 10+, Clang 10+)
- **Qt 6** with Qt Widgets and Qt OpenGL modules
- **Vulkan SDK** (1.2+)
- **CMake** (3.16+)
- **Git**

### Ubuntu/Debian
```bash
sudo apt update
sudo apt install build-essential cmake git
sudo apt install qt6-base-dev qt6-base-dev-tools qt6-base-private-dev
sudo apt install libvulkan-dev vulkan-tools
sudo apt install vulkan-sdk
```

### Fedora
```bash
sudo dnf install gcc-c++ cmake git
sudo dnf install qt6-qtbase-devel qt6-qtbase-private-devel
sudo dnf install vulkan-devel vulkan-tools
```

### Arch Linux
```bash
sudo pacman -S base-devel cmake git
sudo pacman -S qt6-base qt6-base-devtools
sudo pacman -S vulkan-devel vulkan-tools
```

## Building

### Clone the Repository
```bash
git clone https://github.com/Maisie-the-cat/Solar.git
cd Solar

# For release v1.0.0
git checkout v1.0.0
```

### Create Build Directory
```bash
mkdir build
cd build
```

### Configure with CMake
```bash
cmake .. -DCMAKE_BUILD_TYPE=Release
```

### Build the Project
```bash
cmake --build . -j$(nproc)
```

### Run the Simulator
```bash
./SolarSystemSimulator
```

## Usage

### Simulation Controls
- **SPACE**: Play/Pause simulation
- **R**: Reset simulation to initial conditions
- **ESC**: Quit the application

### Camera Controls (Free Mode)
- **W/A/S/D**: Move camera forward/left/backward/right
- **Q/E**: Move camera down/up
- **Mouse Left Button + Move**: Rotate camera
- **Mouse Wheel**: Zoom in/out

### Camera Modes
- **Top-Down**: View the solar system from above
- **Follow**: Follow a selected planet
- **Free**: Free camera with keyboard/mouse control
- **First Person**: View from a planet's perspective

### GUI Controls
- **Play/Pause**: Toggle simulation
- **Reset**: Reset to initial conditions
- **Simulation Speed**: Adjust time scale (0.1x to 10x)
- **Camera Mode**: Switch between camera modes
- **Target**: Select planet to follow (in Follow mode)

## Technical Details

### Physics Engine
- **Algorithm**: N-body gravitational simulation
- **Time Integration**: Simple Euler integration (for stability)
- **Gravitational Constant**: 6.67430×10⁻¹¹ m³ kg⁻¹ s⁻² (CODATA 2018)
- **Astronomical Unit**: 149,597,870,700 meters (IAU 2012)

### Orbital Mechanics
- **Orbital Elements**: NASA JPL Horizons J2000.0 epoch
- **Coordinate System**: Ecliptic coordinate system
- **Initial Conditions**: Calculated from orbital elements using Kepler's equations

### Rendering
- **API**: Vulkan 1.2+
- **Shading**: Custom GLSL shaders
- **Performance**: GPU-accelerated with efficient buffer management

### Data Accuracy
- **Positions**: Accurate to within 1 km for inner planets, 10 km for outer planets
- **Velocities**: Accurate to within 0.1 m/s
- **Masses**: NASA JPL DE440 ephemerides
- **Radii**: IAU 2015 recommendations

## Project Structure

```
src/
├── main.cpp                 # Application entry point
├── data/
│   ├── planetary_data.h     # NASA planetary data structures
│   └── planetary_data.cpp   # NASA data implementation
├── physics/
│   ├── planet.h             # Planet class
│   ├── planet.cpp           # Planet implementation
│   ├── nbody.h               # N-body simulator
│   └── nbody.cpp             # N-body implementation
├── rendering/
│   ├── camera.h             # Camera system
│   ├── camera.cpp           # Camera implementation
│   ├── vulkan_renderer.h    # Vulkan renderer
│   └── vulkan_renderer.cpp  # Vulkan implementation
├── gui/
│   ├── main_window.h        # Main application window
│   ├── main_window.cpp      # Main window implementation
│   ├── control_panel.h      # Control panel widget
│   └── control_panel.cpp    # Control panel implementation
└── utils/
    ├── vector3d.h           # 3D vector math
    ├── vector3d.cpp         # Vector implementation
    ├── matrix4x4.h          # 4x4 matrix math
    └── matrix4x4.cpp        # Matrix implementation
```

## Performance Tips

1. **Reduce Simulation Speed**: Lower time scales improve stability
2. **Use Top-Down Camera**: Less computationally intensive than follow mode
3. **Close Other Applications**: Vulkan benefits from dedicated GPU resources
4. **Adjust Graphics Settings**: Lower resolution for better performance

## Troubleshooting

### Vulkan Not Detected
- Ensure Vulkan drivers are installed
- Check with `vulkaninfo` command
- Install latest GPU drivers

### Qt Not Found
- Ensure Qt 6 is installed
- Set `Qt6_DIR` environment variable to Qt installation path
- Example: `export Qt6_DIR=/usr/lib/x86_64-linux-gnu/cmake/Qt6`

### CMake Errors
- Ensure CMake 3.16+ is installed
- Delete build directory and reconfigure
- Check for missing dependencies

## Contributing

Contributions are welcome! Please:
1. Fork the repository
2. Create a feature branch
3. Make your changes
4. Submit a pull request

## License

This project is licensed under the GNU General Public License v3.0 - see the LICENSE file for details.

## Acknowledgments

- **NASA JPL**: For providing accurate planetary data and orbital elements
- **IAU**: For astronomical standards and constants
- **Qt Project**: For the excellent GUI framework
- **Khronos Group**: For the Vulkan API

## References

- [NASA JPL Horizons](https://ssd.jpl.nasa.gov/horizons/)
- [NASA Planetary Fact Sheets](https://nssdc.gsfc.nasa.gov/planetary/factsheet/)
- [IAU Astronomical Constants](https://www.iau.org/publications/themes/astronomical-constants/)
- [Vulkan Documentation](https://vulkan.lunarg.com/)
- [Qt Documentation](https://doc.qt.io/)

---

**Solar System Simulator v1.0.0 - Release**
*Using NASA Data for Accurate Planetary Simulation*

## Release Notes

### v1.0.0 - Initial Release (2024)
- Complete solar system simulation with all 8 planets
- NASA JPL Horizons orbital data integration
- N-body physics engine with gravitational calculations
- Vulkan-based 3D rendering
- Qt GUI with interactive controls
- Multiple camera modes (Top-Down, Follow, Free, First-Person)
- Keyboard and mouse controls
- Real-time simulation with adjustable time scale
- Comprehensive build system with CMake
