// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "evdev_gamepad.h"

#include <cstdio>
#include <utility>

#ifdef __linux__

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>

namespace {

bool testBit(const unsigned long* bits, int bit) {
    return (bits[bit / (8 * sizeof(unsigned long))] >>
            (bit % (8 * sizeof(unsigned long)))) &
           1UL;
}

// Probe one node: fill a candidate and, when it is a real evdev
// device, its axis ranges. Returns an open fd (caller owns it) or
// -1. A node that opens but does not answer evdev ioctls (a FIFO
// or regular file carrying a synthetic stream) is only accepted
// when `acceptSynthetic` is set (pinned path), with default
// ranges -- that is the hardware-free verification path.
int probeDevice(const std::string& path, bool acceptSynthetic,
                gamepad::DeviceCandidate& candidate,
                gamepad::AxisRanges& ranges, bool& permissionDenied) {
    candidate.path = path;
    const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        if (errno == EACCES || errno == EPERM) permissionDenied = true;
        return -1;
    }
    candidate.accessible = true;

    char name[256] = {};
    if (::ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) < 0) {
        if (!acceptSynthetic) {
            ::close(fd);
            candidate.accessible = false;
            return -1;
        }
        candidate.name = "Synthetic evdev device";
        candidate.hasSouthButton = true;
        candidate.hasLeftStick = true;
        candidate.hasStartButton = true;
        ranges = gamepad::AxisRanges{};
        return fd;
    }
    candidate.name = name;

    unsigned long keyBits[(KEY_MAX + 8 * sizeof(unsigned long)) /
                          (8 * sizeof(unsigned long))] = {};
    unsigned long absBits[(ABS_MAX + 8 * sizeof(unsigned long)) /
                          (8 * sizeof(unsigned long))] = {};
    if (::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits) >= 0) {
        candidate.hasSouthButton = testBit(keyBits, BTN_SOUTH);
        candidate.hasStartButton = testBit(keyBits, BTN_START);
    }
    if (::ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absBits)), absBits) >= 0) {
        candidate.hasLeftStick =
            testBit(absBits, ABS_X) && testBit(absBits, ABS_Y);
    }

    auto readRange = [fd](int axis, gamepad::AxisRange& range) {
        input_absinfo info{};
        if (::ioctl(fd, EVIOCGABS(axis), &info) >= 0 &&
            info.maximum > info.minimum) {
            range = {info.minimum, info.maximum};
        }
    };
    ranges = gamepad::AxisRanges{};
    readRange(ABS_X, ranges.leftX);
    readRange(ABS_Y, ranges.leftY);
    readRange(ABS_RX, ranges.rightX);
    readRange(ABS_RY, ranges.rightY);
    readRange(ABS_Z, ranges.leftTrigger);
    readRange(ABS_RZ, ranges.rightTrigger);
    readRange(ABS_HAT0X, ranges.hatX);
    readRange(ABS_HAT0Y, ranges.hatY);
    return fd;
}

}  // namespace

EvdevGamepad::~EvdevGamepad() {
    if (fd_ >= 0) ::close(fd_);
}

void EvdevGamepad::log(const std::string& message) const {
    std::fprintf(stderr, "[gamepad] %s\n", message.c_str());
}

std::string EvdevGamepad::statusText() const {
    if (!enabled_) return "Gamepad: disabled (--no-gamepad)";
    if (connected()) return "Gamepad: " + deviceName_;
    if (!pinnedPath_.empty())
        return "Gamepad: waiting for " + pinnedPath_;
    if (permissionDenied_)
        return "Gamepad: device found but no permission "
               "(is your user in the 'input' group?)";
    return "Gamepad: none detected";
}

void EvdevGamepad::disconnect(const char* reason) {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
    log("disconnected (" + std::string(reason) + "): " + deviceName_);
    deviceName_.clear();
    devicePath_.clear();
    parser_.reset();
    parser_.mutableState().connected = false;
    readBuffer_.clear();
    nextScan_ = std::chrono::steady_clock::now() +
                std::chrono::seconds(1);
}

bool EvdevGamepad::tryConnect() {
    permissionDenied_ = false;
    pinnedMissing_ = false;

    std::vector<std::string> paths;
    if (!pinnedPath_.empty()) {
        paths.push_back(pinnedPath_);
    } else {
        DIR* dir = ::opendir(scanDir_.c_str());
        if (dir == nullptr) return false;  // no /dev/input at all
        while (const dirent* entry = ::readdir(dir)) {
            const std::string name = entry->d_name;
            if (name.rfind("event", 0) == 0)
                paths.push_back(scanDir_ + "/" + name);
        }
        ::closedir(dir);
        std::sort(paths.begin(), paths.end());
    }

    std::vector<gamepad::DeviceCandidate> candidates;
    std::vector<int> fds;
    std::vector<gamepad::AxisRanges> allRanges;
    for (const std::string& path : paths) {
        gamepad::DeviceCandidate candidate;
        gamepad::AxisRanges ranges;
        const int fd = probeDevice(path, !pinnedPath_.empty(),
                                   candidate, ranges,
                                   permissionDenied_);
        candidates.push_back(candidate);
        fds.push_back(fd);
        allRanges.push_back(ranges);
    }

    const int chosen = gamepad::chooseDevice(candidates);
    for (int i = 0; i < static_cast<int>(fds.size()); ++i) {
        if (i != chosen && fds[static_cast<std::size_t>(i)] >= 0)
            ::close(fds[static_cast<std::size_t>(i)]);
    }
    if (chosen < 0) {
        if (!pinnedPath_.empty()) pinnedMissing_ = true;
        return false;
    }

    const std::size_t idx = static_cast<std::size_t>(chosen);
    fd_ = fds[idx];
    devicePath_ = candidates[idx].path;
    deviceName_ = candidates[idx].name;
    parser_.reset();
    parser_.setRanges(allRanges[idx]);
    parser_.mutableState().connected = true;
    readBuffer_.clear();
    log("connected: " + deviceName_ + " (" + devicePath_ + ")");
    return true;
}

bool EvdevGamepad::readAvailable() {
    std::uint8_t chunk[4096];
    for (;;) {
        const ssize_t n = ::read(fd_, chunk, sizeof(chunk));
        if (n > 0) {
            readBuffer_.insert(readBuffer_.end(), chunk, chunk + n);
            // Parse whole input_event records; keep any partial
            // tail for the next read (FIFO writers may split).
            const std::size_t record = sizeof(input_event);
            std::size_t offset = 0;
            while (readBuffer_.size() - offset >= record) {
                input_event event{};
                std::memcpy(&event, readBuffer_.data() + offset,
                            record);
                parser_.applyEvent(event.type, event.code,
                                   event.value);
                offset += record;
            }
            readBuffer_.erase(readBuffer_.begin(),
                              readBuffer_.begin() +
                                  static_cast<std::ptrdiff_t>(offset));
            if (static_cast<std::size_t>(n) < sizeof(chunk))
                return true;
            continue;
        }
        if (n == 0) return false;  // EOF: unplugged / writer closed
        if (errno == EAGAIN || errno == EWOULDBLOCK) return true;
        if (errno == EINTR) continue;
        return false;  // ENODEV and friends: device went away
    }
}

bool EvdevGamepad::poll() {
    if (!enabled_) return false;
    bool changed = false;
    if (fd_ >= 0 && !readAvailable()) {
        disconnect("device removed");
        changed = true;
    }
    if (fd_ < 0 &&
        std::chrono::steady_clock::now() >= nextScan_) {
        nextScan_ = std::chrono::steady_clock::now() +
                    std::chrono::seconds(1);
        if (tryConnect()) changed = true;
    }
    const std::string status = statusText();
    if (status != lastStatus_) {
        lastStatus_ = status;
        changed = true;
    }
    return changed;
}

#else  // !__linux__: stub so the GUI builds off Linux.

EvdevGamepad::~EvdevGamepad() = default;
void EvdevGamepad::log(const std::string&) const {}
std::string EvdevGamepad::statusText() const {
    return enabled_ ? "Gamepad: not supported on this platform"
                    : "Gamepad: disabled (--no-gamepad)";
}
bool EvdevGamepad::tryConnect() { return false; }
void EvdevGamepad::disconnect(const char*) {}
bool EvdevGamepad::readAvailable() { return false; }
bool EvdevGamepad::poll() { return false; }

#endif
