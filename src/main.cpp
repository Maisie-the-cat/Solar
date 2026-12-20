// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// Entry point. With Qt+Vulkan built in, the GUI is the default and
// --console selects the text simulation. Headless builds always run
// the console simulation.

#include "data/planetary_data.h"
#include "physics/nbody.h"
#include "utils/constants.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#ifdef WITH_QT_GUI
#include "gui/main_window.h"
#include <QApplication>
#endif

namespace {

struct CliOptions {
    bool console = false;
    bool help = false;
    double days = 365.25;
    double epochJd = 0.0;  // 0 = now
    double daysPerSecond = 1.0;
    bool paused = false;
    bool validation = false;
    int captureAfterFrames = 0;
    std::string capturePath;
    double cameraDistanceAu = 14.0;
    std::string followBody;
    int msaaSamples = 4;
    bool rayTracing = false;
    bool includeMoons = true;
    bool allBodies = false;
    int recordFrames = 0;
    int recordFps = 30;
    std::string recordPath;
    bool gamepadEnabled = true;
    std::string gamepadDevice;
    double gamepadDeadzone = 0.15;
};

void printHelp(const char* argv0) {
    std::cout
        << "Solar System Simulator -- Newtonian N-body solar system\n"
        << "with real masses, JPL Keplerian initial conditions and a\n"
        << "Vulkan renderer. GPL-3.0-or-later.\n\n"
        << "Usage: " << argv0 << " [options]\n\n"
        << "  --console            run the text simulation (no GUI)\n"
        << "  --days N             console: simulated days (default 365.25)\n"
        << "  --epoch-jd JD        start epoch as Julian Date (default: now)\n"
        << "  --epoch YYYY-MM-DD   start epoch as a UTC date\n"
        << "  --speed D            GUI: simulated days per second (default 1)\n"
        << "  --paused             GUI: start paused\n"
        << "  --distance AU        GUI: initial camera distance in AU\n"
        << "  --follow NAME        GUI: follow a body (e.g. Saturn)\n"
        << "  --validation         GUI: enable Vulkan validation layers\n"
        << "                       if available\n"
        << "  --capture FILE       GUI: render, save a PNG/PPM frame\n"
        << "                       (by extension), quit\n"
        << "  --capture-frames N   frames to render before capture\n"
        << "                       (default 30)\n"
        << "  --msaa N             GUI: anti-aliasing samples 1/2/4/8\n"
        << "                       (default 4, clamped to GPU support)\n"
        << "  --ray-tracing        GUI: ray-traced shadows if the GPU\n"
        << "                       supports VK_KHR_ray_query\n"
        << "  --planets-only       omit the 62 moons\n"
        << "  --all-bodies         console: list moons as well\n"
        << "  --record-video FILE  GUI: record MP4 (ffmpeg), then quit\n"
        << "  --record-frames N    video frames to record (default 90)\n"
        << "  --record-fps N       video frame rate (default 30)\n"
        << "  --gamepad-device P   GUI: pin a gamepad evdev node\n"
        << "                       (default: scan /dev/input; a FIFO\n"
        << "                       with a synthetic evdev stream\n"
        << "                       also works, for testing)\n"
        << "  --no-gamepad         GUI: disable gamepad input\n"
        << "  --gamepad-deadzone F GUI: stick deadzone 0..0.9\n"
        << "                       (default 0.15, radial)\n"
        << "  --help               this text\n";
}

bool parseDouble(const char* text, double& out) {
    char* end = nullptr;
    out = std::strtod(text, &end);
    return end != text && *end == '\0' && std::isfinite(out);
}

bool parseInt(const char* text, int& out) {
    char* end = nullptr;
    const long value = std::strtol(text, &end, 10);
    if (end == text || *end != '\0' || value < -1000000L ||
        value > 1000000L) {
        return false;
    }
    out = static_cast<int>(value);
    return true;
}

bool parseArgs(int argc, char** argv, CliOptions& opts) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto needValue = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << name << '\n';
                return nullptr;
            }
            return argv[++i];
        };
        if (arg == "--help" || arg == "-h") {
            opts.help = true;
        } else if (arg == "--console") {
            opts.console = true;
        } else if (arg == "--paused") {
            opts.paused = true;
        } else if (arg == "--validation") {
            opts.validation = true;
        } else if (arg == "--days") {
            const char* v = needValue("--days");
            if (!v || !parseDouble(v, opts.days)) return false;
        } else if (arg == "--epoch-jd") {
            const char* v = needValue("--epoch-jd");
            if (!v || !parseDouble(v, opts.epochJd)) return false;
        } else if (arg == "--epoch") {
            const char* v = needValue("--epoch");
            int y = 0, m = 0, d = 0;
            if (!v || std::sscanf(v, "%d-%d-%d", &y, &m, &d) != 3 ||
                m < 1 || m > 12 || d < 1 || d > 31) {
                std::cerr << "bad --epoch date (want YYYY-MM-DD)\n";
                return false;
            }
            opts.epochJd = PlanetaryData::julianDate(y, m, d, 12.0);
        } else if (arg == "--speed") {
            const char* v = needValue("--speed");
            if (!v || !parseDouble(v, opts.daysPerSecond) ||
                opts.daysPerSecond <= 0 || opts.daysPerSecond > 1e6) {
                return false;
            }
        } else if (arg == "--distance") {
            const char* v = needValue("--distance");
            if (!v || !parseDouble(v, opts.cameraDistanceAu) ||
                opts.cameraDistanceAu <= 0 ||
                opts.cameraDistanceAu > 1e6) {
                return false;
            }
        } else if (arg == "--follow") {
            const char* v = needValue("--follow");
            if (!v) return false;
            opts.followBody = v;
        } else if (arg == "--capture") {
            const char* v = needValue("--capture");
            if (!v) return false;
            opts.capturePath = v;
            if (opts.captureAfterFrames == 0) opts.captureAfterFrames = 30;
        } else if (arg == "--ray-tracing") {
            opts.rayTracing = true;
        } else if (arg == "--planets-only") {
            opts.includeMoons = false;
        } else if (arg == "--all-bodies") {
            opts.allBodies = true;
        } else if (arg == "--msaa") {
            const char* v = needValue("--msaa");
            int n = 0;
            if (!v || !parseInt(v, n) ||
                !(n == 1 || n == 2 || n == 4 || n == 8)) {
                std::cerr << "--msaa must be 1, 2, 4 or 8\n";
                return false;
            }
            opts.msaaSamples = n;
        } else if (arg == "--record-video") {
            const char* v = needValue("--record-video");
            if (!v) return false;
            opts.recordPath = v;
            if (opts.recordFrames == 0) opts.recordFrames = 90;
        } else if (arg == "--record-frames") {
            const char* v = needValue("--record-frames");
            int n = 0;
            if (!v || !parseInt(v, n) || n < 1) return false;
            opts.recordFrames = n;
        } else if (arg == "--record-fps") {
            const char* v = needValue("--record-fps");
            int n = 0;
            if (!v || !parseInt(v, n) || n < 1 || n > 240) return false;
            opts.recordFps = n;
        } else if (arg == "--gamepad-device") {
            const char* v = needValue("--gamepad-device");
            if (!v) return false;
            opts.gamepadDevice = v;
        } else if (arg == "--no-gamepad") {
            opts.gamepadEnabled = false;
        } else if (arg == "--gamepad-deadzone") {
            const char* v = needValue("--gamepad-deadzone");
            if (!v || !parseDouble(v, opts.gamepadDeadzone) ||
                opts.gamepadDeadzone < 0.0 ||
                opts.gamepadDeadzone > 0.9) {
                std::cerr << "--gamepad-deadzone must be 0..0.9\n";
                return false;
            }
        } else if (arg == "--capture-frames") {
            const char* v = needValue("--capture-frames");
            int frames = 0;
            if (!v || !parseInt(v, frames) || frames < 1) return false;
            opts.captureAfterFrames = frames;
        } else {
            std::cerr << "unknown option: " << arg << '\n';
            return false;
        }
    }
    return true;
}

void printBodies(const NBodySimulator& sim, const char* title,
                 bool allBodies) {
    std::cout << title << '\n';
    std::printf("%-10s %14s %14s %14s %12s %10s\n", "Body", "x (AU)",
                "y (AU)", "z (AU)", "dist (AU)", "speed km/s");
    const Vector3D sunPos = sim.bodies().front().position;
    for (const Planet& b : sim.bodies()) {
        if (b.isMoon && !allBodies) continue;
        const Vector3D p = b.position * (1.0 / Constants::AU);
        const double dist =
            (b.position - sunPos).magnitude() / Constants::AU;
        std::printf("%-10s %14.6f %14.6f %14.6f %12.6f %10.3f\n",
                    b.name.c_str(), p.x, p.y, p.z, dist,
                    b.velocity.magnitude() / 1000.0);
    }
}

int runConsole(const CliOptions& opts) {
    const double epoch = opts.epochJd > 0.0
                             ? opts.epochJd
                             : PlanetaryData::julianDateNow();
    NBodySimulator sim;
    sim.initializeSolarSystem(epoch, opts.includeMoons);
    int y, mo, d;
    double h;
    PlanetaryData::calendarFromJulian(epoch, y, mo, d, h);
    std::printf("Solar System Simulator (console)\n"
                "Epoch: %04d-%02d-%02d (JD %.2f), %zu bodies, "
                "barycentric frame\n\n",
                y, mo, d, epoch, sim.bodies().size());
    printBodies(sim, "Initial state (ecliptic J2000):", opts.allBodies);
    const double energy0 = sim.totalEnergy();
    std::printf("\nTotal energy: %.10e J\nTotal momentum: %.3e kg m/s\n\n",
                energy0, sim.totalMomentum().magnitude());

    sim.advance(opts.days * Constants::SECONDS_PER_DAY);

    std::printf("After %.2f simulated days:\n", opts.days);
    printBodies(sim, "Final state:", opts.allBodies);
    const double energy1 = sim.totalEnergy();
    std::printf("\nTotal energy: %.10e J (relative drift %.3e)\n"
                "Total momentum: %.3e kg m/s\n",
                energy1, (energy1 - energy0) / energy0,
                sim.totalMomentum().magnitude());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    CliOptions opts;
    if (!parseArgs(argc, argv, opts)) {
        printHelp(argv[0]);
        return 2;
    }
    if (opts.help) {
        printHelp(argv[0]);
        return 0;
    }
    try {
#ifdef WITH_QT_GUI
        if (!opts.console) {
            QApplication app(argc, argv);
            QApplication::setApplicationName("Solar System Simulator");
            QApplication::setApplicationVersion("2.0.0");
            MainWindow::Options windowOptions;
            windowOptions.epochJulianDate = opts.epochJd;
            windowOptions.daysPerSecond = opts.daysPerSecond;
            windowOptions.startPaused = opts.paused;
            windowOptions.validationLayers = opts.validation;
            windowOptions.captureAfterFrames = opts.captureAfterFrames;
            windowOptions.capturePath = opts.capturePath;
            windowOptions.cameraDistanceAu = opts.cameraDistanceAu;
            windowOptions.followBody = opts.followBody;
            windowOptions.msaaSamples = opts.msaaSamples;
            windowOptions.rayTracing = opts.rayTracing;
            windowOptions.includeMoons = opts.includeMoons;
            windowOptions.recordFrames = opts.recordFrames;
            windowOptions.recordFps = opts.recordFps;
            windowOptions.recordPath = opts.recordPath;
            windowOptions.gamepadEnabled = opts.gamepadEnabled;
            windowOptions.gamepadDevice = opts.gamepadDevice;
            windowOptions.gamepadDeadzone = opts.gamepadDeadzone;
            MainWindow window(windowOptions);
            window.show();
            return app.exec();
        }
#else
        (void)opts;
#endif
        return runConsole(opts);
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
}
