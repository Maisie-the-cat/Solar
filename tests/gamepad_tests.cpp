// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// Hardware-free gamepad tests: evdev event parsing, axis
// normalisation, radial deadzones, button edge detection and
// auto-repeat, action mapping, hotplug device selection, camera
// pan -- and, on Linux, a synthetic evdev FIFO driven through the
// real EvdevGamepad backend (connect, events, disconnect,
// reconnect). This is the verification that stands in for a real
// Steam Deck, which remains UNVERIFIED (see README).

#include "../src/input/evdev_gamepad.h"
#include "../src/input/gamepad_state.h"
#include "../src/rendering/camera.h"

#include <cmath>
#include <iostream>
#include <string>

#ifdef __linux__
#include <fcntl.h>
#include <linux/input.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <thread>
#endif

namespace {
int failures = 0;

void check(bool ok, const std::string& name) {
    std::cout << (ok ? "PASS  " : "FAIL  ") << name << '\n';
    if (!ok) ++failures;
}

bool near(double a, double b, double tol = 1e-9) {
    return std::abs(a - b) <= tol;
}

using namespace gamepad;

void testNormalisation() {
    check(near(normaliseCentred(-32768, {-32768, 32767}), -1.0, 1e-4),
          "stick axis min normalises to -1");
    check(near(normaliseCentred(32767, {-32768, 32767}), 1.0, 1e-4),
          "stick axis max normalises to +1");
    check(near(normaliseCentred(0, {-32768, 32767}), 0.0, 1e-4),
          "stick axis centre normalises to 0");
    check(near(normaliseCentred(100000, {-32768, 32767}), 1.0),
          "out-of-range stick value clamps");
    check(normaliseCentred(5, {10, 10}) == 0.0,
          "degenerate axis range yields 0, not NaN");
    check(near(normaliseTrigger(0, {0, 255}), 0.0) &&
              near(normaliseTrigger(255, {0, 255}), 1.0) &&
              near(normaliseTrigger(1023, {0, 1023}), 1.0),
          "trigger axes normalise 0..1 for 8- and 10-bit ranges");
}

void testDeadzone() {
    const StickVector inside = applyRadialDeadzone(0.1, 0.05, 0.15);
    check(inside.x == 0.0 && inside.y == 0.0,
          "stick inside radial deadzone is centred");
    const StickVector full = applyRadialDeadzone(1.0, 0.0, 0.15);
    check(near(full.x, 1.0) && near(full.y, 0.0),
          "full deflection still reaches 1 after deadzone rescale");
    const StickVector diag = applyRadialDeadzone(0.6, 0.8, 0.15);
    check(near(std::hypot(diag.x, diag.y), 1.0) &&
              near(diag.x / diag.y, 0.75),
          "radial deadzone preserves direction");
    const StickVector half = applyRadialDeadzone(0.575, 0.0, 0.15);
    check(near(half.x, 0.5, 1e-9),
          "deadzone rescale is linear above the threshold");
    check(applyTriggerDeadzone(0.04) == 0.0 &&
              near(applyTriggerDeadzone(1.0), 1.0),
          "trigger deadzone drops rest noise, keeps full pull");
}

EvdevParser connectedParser() {
    EvdevParser parser;
    parser.mutableState().connected = true;
    return parser;
}

void testParser() {
    EvdevParser p = connectedParser();
    p.applyEvent(kEvAbs, kAbsX, 32767);
    p.applyEvent(kEvAbs, kAbsY, -32768);
    p.applyEvent(kEvAbs, kAbsRx, -32768);
    p.applyEvent(kEvAbs, kAbsRz, 255);
    p.applyEvent(kEvAbs, kAbsZ, 0);
    check(p.state().leftX > 0.99 && p.state().leftY < -0.99 &&
              p.state().rightX < -0.99 &&
              near(p.state().rightTrigger, 1.0) &&
              near(p.state().leftTrigger, 0.0),
          "parser maps stick/trigger axes");

    p.applyEvent(kEvKey, kBtnSouth, 1);
    p.applyEvent(kEvKey, kBtnStart, 1);
    p.applyEvent(kEvKey, kBtnTl, 1);
    check(p.state().down(Button::A) && p.state().down(Button::Start) &&
              p.state().down(Button::LeftBumper),
          "parser maps A/Start/LB buttons");
    p.applyEvent(kEvKey, kBtnSouth, 2);  // autorepeat
    check(p.state().down(Button::A),
          "kernel autorepeat does not release a button");
    p.applyEvent(kEvKey, kBtnSouth, 0);
    check(!p.state().down(Button::A), "button release clears state");
    p.applyEvent(kEvSyn, 0, 0);
    p.applyEvent(kEvKey, 0x2c0, 1);  // unknown code
    check(p.state().down(Button::Start),
          "EV_SYN and unknown codes are ignored");

    // D-pad via hat axes, then via buttons.
    p.applyEvent(kEvAbs, kAbsHat0X, 1);
    p.applyEvent(kEvAbs, kAbsHat0Y, -1);
    check(p.state().dpadX() == 1 && p.state().dpadY() == -1,
          "hat axes drive the D-pad");
    p.applyEvent(kEvAbs, kAbsHat0X, 0);
    p.applyEvent(kEvAbs, kAbsHat0Y, 0);
    check(p.state().dpadX() == 0 && p.state().dpadY() == 0,
          "hat returning to centre releases the D-pad");
    p.applyEvent(kEvKey, kBtnDpadDown, 1);
    check(p.state().dpadY() == 1, "BTN_DPAD_* buttons drive the D-pad");

    // Digital trigger fallback only until an analog axis is seen.
    EvdevParser digital = connectedParser();
    digital.applyEvent(kEvKey, kBtnTr2, 1);
    check(near(digital.state().rightTrigger, 1.0),
          "digital RT drives trigger when no analog axis exists");
    digital.applyEvent(kEvAbs, kAbsRz, 64);
    digital.applyEvent(kEvKey, kBtnTr2, 0);
    check(near(digital.state().rightTrigger, 64.0 / 255.0),
          "analog trigger wins once seen; digital release ignored");

    p.reset();
    check(!p.state().down(Button::Start) && p.state().leftX == 0.0 &&
              p.state().connected,
          "reset (disconnect) centres everything, keeps flag");
}

void testIntent() {
    State s;
    s.connected = true;
    s.leftX = 1.0;    // orbit right
    s.leftY = -1.0;   // stick up: raise camera
    s.rightX = 1.0;   // pan right
    s.rightY = -1.0;  // pan up
    s.rightTrigger = 1.0;
    const Intent intent = computeIntent(s);
    check(intent.orbitYawRadPerSecond > 0 &&
              intent.orbitPitchRadPerSecond > 0,
          "left stick right/up orbits right/up");
    check(intent.panRightFractionPerSecond > 0 &&
              intent.panUpFractionPerSecond > 0,
          "right stick right/up pans right/up");
    check(intent.zoomLogPerSecond > 0, "RT zooms in");
    s.rightTrigger = 0.0;
    s.leftTrigger = 1.0;
    check(computeIntent(s).zoomLogPerSecond < 0, "LT zooms out");
    s.leftTrigger = 1.0;
    s.rightTrigger = 1.0;
    check(near(computeIntent(s).zoomLogPerSecond, 0.0),
          "both triggers cancel");
    State idle;
    idle.connected = true;
    idle.leftX = 0.05;  // inside deadzone: stick drift
    const Intent still = computeIntent(idle);
    check(still.orbitYawRadPerSecond == 0.0 &&
              still.zoomLogPerSecond == 0.0,
          "resting stick drift produces no motion");
    State disconnected = s;
    disconnected.connected = false;
    check(computeIntent(disconnected).orbitYawRadPerSecond == 0.0,
          "disconnected pad produces no intent");
    // Frame-rate independence is by construction (rates x dt);
    // pin the full-deflection rate so it cannot silently change.
    State full;
    full.connected = true;
    full.leftX = 1.0;
    check(near(computeIntent(full).orbitYawRadPerSecond,
               kOrbitRateRadPerSecond),
          "full deflection orbits at the documented rate");
}

void testEdgesAndRepeat() {
    ActionTracker tracker;
    State s;
    s.connected = true;
    check(tracker.poll(s, 0.0).empty(), "no press, no action");
    s.buttons[static_cast<std::size_t>(Button::A)] = true;
    auto fired = tracker.poll(s, 0.1);
    check(fired.size() == 1 && fired[0] == Action::Follow,
          "A press edge fires Follow once");
    check(tracker.poll(s, 0.2).empty() &&
              tracker.poll(s, 5.0).empty(),
          "holding A does not re-fire (no repeat)");
    s.buttons[static_cast<std::size_t>(Button::A)] = false;
    check(tracker.poll(s, 5.1).empty(), "release fires nothing");

    // D-pad repeat: edge, silence during delay, then interval.
    s.buttons[static_cast<std::size_t>(Button::DpadDown)] = true;
    fired = tracker.poll(s, 10.0);
    check(fired.size() == 1 && fired[0] == Action::MenuDown,
          "D-pad down edge fires MenuDown");
    check(tracker.poll(s, 10.0 + kRepeatDelaySeconds - 0.01).empty(),
          "no repeat before the repeat delay");
    fired = tracker.poll(s, 10.0 + kRepeatDelaySeconds + 0.001);
    check(fired.size() == 1 && fired[0] == Action::MenuDown,
          "held D-pad repeats after the delay");
    fired = tracker.poll(s, 10.0 + kRepeatDelaySeconds +
                                kRepeatIntervalSeconds + 0.002);
    check(fired.size() == 1, "held D-pad keeps repeating");
    // A long frame must not burst catch-up repeats.
    fired = tracker.poll(s, 30.0);
    check(fired.size() == 1, "long frame fires one repeat, not a burst");
    s.buttons[static_cast<std::size_t>(Button::DpadDown)] = false;
    tracker.poll(s, 30.1);

    // Every mapped button fires its documented action.
    const struct {
        Button button;
        Action action;
    } mapping[] = {
        {Button::B, Action::Back},
        {Button::X, Action::ToggleMoons},
        {Button::Y, Action::ToggleTrails},
        {Button::LeftBumper, Action::PreviousBody},
        {Button::RightBumper, Action::NextBody},
        {Button::Start, Action::PauseResume},
        {Button::Select, Action::CycleCameraMode},
        {Button::LeftStick, Action::ResetZoom},
        {Button::RightStick, Action::ResetPan},
        {Button::DpadUp, Action::MenuUp},
        {Button::DpadLeft, Action::MenuLeft},
        {Button::DpadRight, Action::MenuRight},
    };
    double t = 40.0;
    for (const auto& m : mapping) {
        State one;
        one.connected = true;
        one.buttons[static_cast<std::size_t>(m.button)] = true;
        const auto got = tracker.poll(one, t);
        check(got.size() == 1 && got[0] == m.action,
              std::string("button maps to ") + actionName(m.action));
        State cleared;
        cleared.connected = true;
        tracker.poll(cleared, t + 0.01);
        t += 1.0;
    }

    // Disconnect while held: no stuck action on reconnect.
    State held;
    held.connected = true;
    held.buttons[static_cast<std::size_t>(Button::Start)] = true;
    tracker.poll(held, 100.0);
    State gone;
    gone.connected = false;
    check(tracker.poll(gone, 100.1).empty(),
          "disconnect fires nothing");
    const auto refired = tracker.poll(held, 100.2);
    check(refired.size() == 1 && refired[0] == Action::PauseResume,
          "reconnect with button held is a fresh edge, not stuck");
}

void testDeviceSelection() {
    const std::vector<DeviceCandidate> none;
    check(chooseDevice(none) == -1, "no devices: none chosen");
    const std::vector<DeviceCandidate> desktop = {
        {"/dev/input/event0", "AT Translated Set 2 keyboard", true,
         false, false, false},
        {"/dev/input/event1", "SynPS/2 Synaptics TouchPad", true,
         false, true, false},  // axes but no A button
        {"/dev/input/event2", "Steam Deck", true, true, true, true},
        {"/dev/input/event3", "Microsoft X-Box 360 pad", true, true,
         true, true},
    };
    check(chooseDevice(desktop) == 2,
          "Deck/Xbox pad chosen over keyboard/touchpad");
    const std::vector<DeviceCandidate> denied = {
        {"/dev/input/event0", "Steam Deck", false, true, true, true},
    };
    check(chooseDevice(denied) == -1,
          "inaccessible device is not chosen (permission hint path)");
    const std::vector<DeviceCandidate> generic = {
        {"/dev/input/event5", "Generic USB Joystick", true, true, true,
         false},
    };
    check(chooseDevice(generic) == 0,
          "generic pad with A+stick is usable");
    check(looksLikeGamepadName("Steam Deck") &&
              looksLikeGamepadName("Wireless Controller") &&
              !looksLikeGamepadName("AT Translated Set 2 keyboard"),
          "gamepad name recognition");
}

void testCameraPan() {
    Camera camera;
    camera.setYawPitch(0.0, 0.0);  // camera on +Z looking at origin
    camera.setTargetAu({0, 0, 0});
    camera.pan(1.0, 0.0);
    check(near(camera.targetAu().x, 1.0) &&
              near(camera.targetAu().y, 0.0) &&
              near(camera.targetAu().z, 0.0),
          "pan right moves target along screen +X at yaw 0");
    camera.pan(0.0, 1.0);
    check(near(camera.targetAu().y, 1.0),
          "pan up moves target along screen +Y at pitch 0");
    // Position keeps the same offset from the panned target.
    const Vector3D offset = camera.positionAu() - camera.targetAu();
    check(near(offset.magnitude(), camera.distanceAu()),
          "pan preserves camera distance");
    camera.resetPan();
    check(near(camera.targetAu().magnitude(), 0.0),
          "resetPan returns to the tracked target");
    camera.setMode(CameraMode::TopDown);
    camera.pan(2.0, 3.0);
    check(near(camera.targetAu().x, 2.0) &&
              near(camera.targetAu().z, -3.0),
          "top-down pan: right +X, up -Z");
}

#ifdef __linux__
void writeEvent(int fd, std::uint16_t type, std::uint16_t code,
                std::int32_t value) {
    input_event event{};
    event.type = type;
    event.code = code;
    event.value = value;
    const ssize_t written = ::write(fd, &event, sizeof(event));
    (void)written;
}

// Drive the real backend with a synthetic evdev stream over a
// FIFO: connect (pinned path), stick + button events, disconnect
// (writer closes), reconnect (new writer). This exercises the
// same read/parse/hotplug code a real /dev/input device uses;
// only the kernel device itself is absent.
void testSyntheticBackend() {
    // Under the working directory (the build tree in CI), not a
    // publicly writable /tmp: mkdtemp creates it mode 0700.
    char dirTemplate[] = "solar-gamepad-test-XXXXXX";
    const char* dir = ::mkdtemp(dirTemplate);
    check(dir != nullptr, "synthetic test temp dir");
    if (dir == nullptr) return;
    const std::string fifo = std::string(dir) + "/event-pad";
    check(::mkfifo(fifo.c_str(), 0600) == 0, "synthetic FIFO created");

    EvdevGamepad pad;
    pad.setPinnedPath(fifo);
    check(!pad.connected() &&
              pad.statusText().find("waiting") != std::string::npos,
          "backend waits for pinned device, GUI unaffected");

    // Opening a FIFO for writing blocks until a reader appears;
    // the backend opens O_NONBLOCK, so poll first, then write.
    pad.poll();
    const int writer = ::open(fifo.c_str(), O_WRONLY | O_NONBLOCK);
    check(writer >= 0, "synthetic writer attached");
    if (writer < 0) return;
    pad.poll();
    check(pad.connected(), "backend connects to synthetic device");
    check(pad.statusText().find("Synthetic") != std::string::npos,
          "status names the connected device");

    writeEvent(writer, kEvAbs, kAbsX, 32767);
    writeEvent(writer, kEvKey, kBtnSouth, 1);
    writeEvent(writer, kEvSyn, 0, 0);
    pad.poll();
    check(pad.state().leftX > 0.99 && pad.state().down(Button::A),
          "synthetic stick/button events reach the state");

    // Split a record across two writes: parser must reassemble.
    input_event event{};
    event.type = kEvKey;
    event.code = kBtnStart;
    event.value = 1;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&event);
    const ssize_t first = ::write(writer, bytes, 7);
    pad.poll();
    check(first == 7 && !pad.state().down(Button::Start),
          "partial record is buffered, not misparsed");
    const ssize_t rest =
        ::write(writer, bytes + 7, sizeof(event) - 7);
    pad.poll();
    check(rest == static_cast<ssize_t>(sizeof(event) - 7) &&
              pad.state().down(Button::Start),
          "split record reassembles into the Start press");

    ::close(writer);
    // EOF is noticed on read; poll until disconnect or timeout.
    for (int i = 0; i < 50 && pad.connected(); ++i) {
        pad.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    check(!pad.connected() && !pad.state().down(Button::A) &&
              pad.state().leftX == 0.0,
          "disconnect detected; state centred, nothing stuck");

    // Reconnect: a fresh writer on the same FIFO (hotplug path).
    // Rescan is throttled (~1 s), so poll with a deadline.
    int writer2 = -1;
    for (int i = 0; i < 200 && !pad.connected(); ++i) {
        pad.poll();
        if (writer2 < 0)
            writer2 = ::open(fifo.c_str(), O_WRONLY | O_NONBLOCK);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    check(pad.connected() && writer2 >= 0,
          "backend reconnects after disconnect (hotplug)");
    if (writer2 >= 0) {
        writeEvent(writer2, kEvKey, kBtnEast, 1);
        pad.poll();
        check(pad.state().down(Button::B),
              "events flow again after reconnect");
        ::close(writer2);
    }
    ::unlink(fifo.c_str());
    ::rmdir(dir);

    // Scanning an empty/nonexistent directory is a quiet no-op.
    EvdevGamepad scanning;
    scanning.setScanDirectory("/nonexistent-solar-input-dir");
    scanning.poll();
    check(!scanning.connected() &&
              scanning.statusText().find("none") != std::string::npos,
          "no /dev/input: status says none, no crash");
}
#endif  // __linux__

}  // namespace

int main() {
    testNormalisation();
    testDeadzone();
    testParser();
    testIntent();
    testEdgesAndRepeat();
    testDeviceSelection();
    testCameraPan();
#ifdef __linux__
    testSyntheticBackend();
#endif
    std::cout << (failures == 0 ? "ALL GAMEPAD TESTS PASSED\n"
                                : "GAMEPAD TEST FAILURES PRESENT\n");
    return failures == 0 ? 0 : 1;
}
