#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// Native gamepad support (Steam Deck built-in controls and generic
// Linux gamepads), with no Steam Input, SDL or Qt Gamepad
// dependency: Qt 6 removed the Qt 5 Gamepad module, and SDL would
// be a new runtime dependency for one input device. Instead the
// Linux evdev interface (/dev/input/event*, linux/input.h) is read
// directly -- see evdev_gamepad.* -- and everything above the raw
// device is the platform-independent, hardware-free logic in this
// file, so mapping, deadzones, edge detection and key repeat are
// unit-tested without a controller attached (tests/gamepad_tests).
//
// REAL STEAM DECK HARDWARE IS UNVERIFIED. This was developed and
// tested against synthetic evdev event streams and the documented
// evdev gamepad code assignments (the Xbox-style layout the Deck's
// controls and most Linux gamepads expose). See README "Steam Deck
// / gamepad controls" for what that does and does not prove.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace gamepad {

// Configurable defaults. The stick deadzone is radial (applied to
// the 2-D magnitude, direction preserved) and can be overridden at
// runtime with --gamepad-deadzone.
inline constexpr double kDefaultStickDeadzone = 0.15;
inline constexpr double kTriggerDeadzone = 0.05;
// Continuous rates at full deflection; multiplied by the real
// frame dt by the caller, so motion is frame-rate independent.
inline constexpr double kOrbitRateRadPerSecond = 1.8;
inline constexpr double kPanRateFractionPerSecond = 0.8;  // x distance
inline constexpr double kZoomRatePerSecond = 1.6;         // log factor
// Held-button auto-repeat (D-pad and bumpers only).
inline constexpr double kRepeatDelaySeconds = 0.40;
inline constexpr double kRepeatIntervalSeconds = 0.12;

// evdev event types/codes (linux/input-event-codes.h values, kept
// as plain constants so this header needs no Linux headers and the
// tests run anywhere).
inline constexpr std::uint16_t kEvSyn = 0x00;
inline constexpr std::uint16_t kEvKey = 0x01;
inline constexpr std::uint16_t kEvAbs = 0x03;

inline constexpr std::uint16_t kAbsX = 0x00;      // left stick X
inline constexpr std::uint16_t kAbsY = 0x01;      // left stick Y
inline constexpr std::uint16_t kAbsZ = 0x02;      // left trigger (Xbox)
inline constexpr std::uint16_t kAbsRx = 0x03;     // right stick X
inline constexpr std::uint16_t kAbsRy = 0x04;     // right stick Y
inline constexpr std::uint16_t kAbsRz = 0x05;     // right trigger (Xbox)
inline constexpr std::uint16_t kAbsHat0X = 0x10;  // D-pad X
inline constexpr std::uint16_t kAbsHat0Y = 0x11;  // D-pad Y

inline constexpr std::uint16_t kBtnSouth = 0x130;   // A / Cross
inline constexpr std::uint16_t kBtnEast = 0x131;    // B / Circle
inline constexpr std::uint16_t kBtnNorth = 0x133;   // Y / Triangle
inline constexpr std::uint16_t kBtnWest = 0x134;    // X / Square
inline constexpr std::uint16_t kBtnTl = 0x136;      // LB / L1
inline constexpr std::uint16_t kBtnTr = 0x137;      // RB / R1
inline constexpr std::uint16_t kBtnTl2 = 0x138;     // LT / L2 (digital)
inline constexpr std::uint16_t kBtnTr2 = 0x139;     // RT / R2 (digital)
inline constexpr std::uint16_t kBtnSelect = 0x13a;  // View / Share
inline constexpr std::uint16_t kBtnStart = 0x13b;   // Menu / Options
inline constexpr std::uint16_t kBtnMode = 0x13c;    // Steam / Guide
inline constexpr std::uint16_t kBtnThumbL = 0x13d;  // L3
inline constexpr std::uint16_t kBtnThumbR = 0x13e;  // R3
inline constexpr std::uint16_t kBtnDpadUp = 0x220;
inline constexpr std::uint16_t kBtnDpadDown = 0x221;
inline constexpr std::uint16_t kBtnDpadLeft = 0x222;
inline constexpr std::uint16_t kBtnDpadRight = 0x223;

enum class Button : std::size_t {
    A = 0,   // south
    B,       // east
    X,       // west
    Y,       // north
    LeftBumper,
    RightBumper,
    Select,  // View
    Start,   // Menu
    LeftStick,
    RightStick,
    DpadUp,
    DpadDown,
    DpadLeft,
    DpadRight,
    Count
};

// One normalised snapshot. Sticks are -1..1 (Y down positive, as
// evdev reports), triggers 0..1. D-pad is merged from the hat axes
// and/or BTN_DPAD_* buttons, whichever the device provides.
struct State {
    double leftX = 0.0;
    double leftY = 0.0;
    double rightX = 0.0;
    double rightY = 0.0;
    double leftTrigger = 0.0;
    double rightTrigger = 0.0;
    std::array<bool, static_cast<std::size_t>(Button::Count)> buttons{};
    bool connected = false;

    bool down(Button b) const {
        return buttons[static_cast<std::size_t>(b)];
    }
    int dpadX() const {
        return (down(Button::DpadRight) ? 1 : 0) -
               (down(Button::DpadLeft) ? 1 : 0);
    }
    int dpadY() const {
        return (down(Button::DpadDown) ? 1 : 0) -
               (down(Button::DpadUp) ? 1 : 0);
    }
};

// Raw axis range as reported by EVIOCGABS. Defaults match the
// common Xbox-style ranges and are what a synthetic event stream
// (no ioctls) is interpreted with.
struct AxisRange {
    int minimum = -32768;
    int maximum = 32767;
};

struct AxisRanges {
    AxisRange leftX, leftY, rightX, rightY;
    AxisRange leftTrigger{0, 255};
    AxisRange rightTrigger{0, 255};
    AxisRange hatX{-1, 1};
    AxisRange hatY{-1, 1};
};

// Normalise a centred axis to -1..1 and a trigger axis to 0..1.
// Degenerate ranges (max <= min) yield 0 rather than dividing by
// zero; out-of-range raw values are clamped.
double normaliseCentred(int raw, AxisRange range);
double normaliseTrigger(int raw, AxisRange range);

// Radial deadzone: magnitudes at or below `deadzone` become 0;
// above it the magnitude is rescaled to 0..1 so full deflection
// still reaches 1. Direction is preserved.
struct StickVector {
    double x = 0.0;
    double y = 0.0;
};
StickVector applyRadialDeadzone(double x, double y, double deadzone);
double applyTriggerDeadzone(double value,
                            double deadzone = kTriggerDeadzone);

// Translates raw evdev (type, code, value) triples into a State.
// Unknown codes are ignored; EV_SYN and autorepeat key events
// (value 2) do not change button state. Digital trigger buttons
// (BTN_TL2/BTN_TR2) drive the trigger value only when no analog
// trigger axis event has ever been seen, so pads that report both
// keep analog control.
class EvdevParser {
public:
    void setRanges(const AxisRanges& ranges) { ranges_ = ranges; }
    void applyEvent(std::uint16_t type, std::uint16_t code,
                    std::int32_t value);
    void reset();  // disconnect: back to centred/released
    const State& state() const { return state_; }
    State& mutableState() { return state_; }

private:
    AxisRanges ranges_;
    State state_;
    bool sawAnalogLeftTrigger_ = false;
    bool sawAnalogRightTrigger_ = false;
    int hatX_ = 0;
    int hatY_ = 0;
    void syncDpadFromHat();
};

// Discrete actions fired on a button press edge (plus auto-repeat
// for D-pad/bumpers). The GUI interprets them; while a menu is
// open, Follow/Back/D-pad act on the menu instead (see README).
enum class Action {
    Follow,          // A
    Back,            // B
    ToggleMoons,     // X
    ToggleTrails,    // Y
    PreviousBody,    // LB (repeats)
    NextBody,        // RB (repeats)
    PauseResume,     // Start
    CycleCameraMode, // Select/View
    ResetZoom,       // L3
    ResetPan,        // R3
    MenuUp,          // D-pad up (repeats)
    MenuDown,        // D-pad down (repeats)
    MenuLeft,        // D-pad left (repeats)
    MenuRight,       // D-pad right (repeats)
};

const char* actionName(Action action);

// Continuous per-frame intent derived from the sticks/triggers.
// Rates are per second; the caller multiplies by dt.
struct Intent {
    double orbitYawRadPerSecond = 0.0;
    double orbitPitchRadPerSecond = 0.0;
    double panRightFractionPerSecond = 0.0;  // x camera distance
    double panUpFractionPerSecond = 0.0;
    double zoomLogPerSecond = 0.0;  // exp(rate*dt) zoom factor
};

Intent computeIntent(const State& state,
                     double stickDeadzone = kDefaultStickDeadzone);

// Edge detection + auto-repeat. poll() is called once per frame
// with a monotonic time in seconds; it returns the actions fired
// this frame. A button held across a disconnect must not fire on
// reconnect: reset() clears all history.
class ActionTracker {
public:
    std::vector<Action> poll(const State& state, double nowSeconds);
    void reset();

private:
    struct ButtonHistory {
        bool wasDown = false;
        double downSince = 0.0;
        double nextRepeat = 0.0;
    };
    std::array<ButtonHistory,
               static_cast<std::size_t>(Button::Count)>
        history_{};
};

// Hotplug candidate selection (pure, so it is testable without
// /dev/input): the evdev backend probes each /dev/input/event*
// node into one of these, and chooseDevice() picks the gamepad.
struct DeviceCandidate {
    std::string path;
    std::string name;
    bool accessible = false;   // opened successfully
    bool hasSouthButton = false;
    bool hasLeftStick = false;
    bool hasStartButton = false;
};

// A usable gamepad needs at least the A button and the left stick
// (this excludes keyboards, mice, touchpads, the Deck's lizard-mode
// keyboard/mouse emulation and plain accelerometers). Among usable
// devices, names that look like a Deck/Xbox/gamepad controller are
// preferred; ties break by path for determinism. Returns -1 when
// nothing usable is present.
int chooseDevice(const std::vector<DeviceCandidate>& candidates);
bool looksLikeGamepadName(const std::string& name);

}  // namespace gamepad
