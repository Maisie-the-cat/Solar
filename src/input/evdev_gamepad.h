#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// Linux evdev backend for native gamepad input: scans
// /dev/input/event* for a gamepad (Steam Deck built-in controls as
// the kernel exposes them, Xbox/PlayStation/generic pads), reads
// it non-blocking, and hotplugs -- disconnect and reconnect are
// handled by rescanning, and with no controller the GUI simply
// runs as before. No Steam Input, SDL or extra dependency.
//
// On non-Linux platforms this compiles to a stub that always
// reports "no gamepad", so the Qt GUI still builds there.
//
// A specific device can be pinned with --gamepad-device PATH
// (useful on a Deck to force the built-in controls, and for
// testing: a FIFO carrying a synthetic evdev stream is accepted
// and interpreted with default axis ranges, which is how this was
// verified without real Deck hardware -- see README).

#include "gamepad_state.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

class EvdevGamepad {
public:
    EvdevGamepad() = default;
    ~EvdevGamepad();
    EvdevGamepad(const EvdevGamepad&) = delete;
    EvdevGamepad& operator=(const EvdevGamepad&) = delete;

    // Pin one device path instead of scanning (empty = scan).
    void setPinnedPath(std::string path) { pinnedPath_ = std::move(path); }
    // Directory scanned for event* nodes (default /dev/input;
    // overridable for tests).
    void setScanDirectory(std::string dir) { scanDir_ = std::move(dir); }
    void setEnabled(bool enabled) { enabled_ = enabled; }

    // Call once per frame: drains pending events, rescans about
    // once a second while disconnected, detects disconnect.
    // Returns true when connection state or device name changed.
    bool poll();

    bool connected() const { return fd_ >= 0; }
    const std::string& deviceName() const { return deviceName_; }
    const gamepad::State& state() const { return parser_.state(); }
    // Human-readable status for the status bar, e.g.
    // "Gamepad: Steam Deck" / "Gamepad: none detected" /
    // "Gamepad: found but no permission (input group?)".
    std::string statusText() const;

private:
    bool tryConnect();          // scan or open pinned path
    void disconnect(const char* reason);
    bool readAvailable();       // false => device went away
    void log(const std::string& message) const;

    bool enabled_ = true;
    std::string pinnedPath_;
    std::string scanDir_ = "/dev/input";
    int fd_ = -1;
    std::string devicePath_;
    std::string deviceName_;
    bool permissionDenied_ = false;
    bool pinnedMissing_ = false;
    gamepad::EvdevParser parser_;
    std::vector<std::uint8_t> readBuffer_;
    std::chrono::steady_clock::time_point nextScan_{};
    std::string lastStatus_;
};
