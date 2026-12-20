// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "gamepad_state.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace gamepad {
namespace {

bool repeats(Button b) {
    return b == Button::DpadUp || b == Button::DpadDown ||
           b == Button::DpadLeft || b == Button::DpadRight ||
           b == Button::LeftBumper || b == Button::RightBumper;
}

Action actionFor(Button b) {
    switch (b) {
        case Button::A: return Action::Follow;
        case Button::B: return Action::Back;
        case Button::X: return Action::ToggleMoons;
        case Button::Y: return Action::ToggleTrails;
        case Button::LeftBumper: return Action::PreviousBody;
        case Button::RightBumper: return Action::NextBody;
        case Button::Start: return Action::PauseResume;
        case Button::Select: return Action::CycleCameraMode;
        case Button::LeftStick: return Action::ResetZoom;
        case Button::RightStick: return Action::ResetPan;
        case Button::DpadUp: return Action::MenuUp;
        case Button::DpadDown: return Action::MenuDown;
        case Button::DpadLeft: return Action::MenuLeft;
        case Button::DpadRight: return Action::MenuRight;
        case Button::Count: break;
    }
    return Action::Follow;  // unreachable; Count is not a button
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

}  // namespace

double normaliseCentred(int raw, AxisRange range) {
    if (range.maximum <= range.minimum) return 0.0;
    const double centre =
        (static_cast<double>(range.minimum) + range.maximum) / 2.0;
    const double half =
        (static_cast<double>(range.maximum) - range.minimum) / 2.0;
    return std::clamp((raw - centre) / half, -1.0, 1.0);
}

double normaliseTrigger(int raw, AxisRange range) {
    if (range.maximum <= range.minimum) return 0.0;
    const double span =
        static_cast<double>(range.maximum) - range.minimum;
    return std::clamp((raw - range.minimum) / span, 0.0, 1.0);
}

StickVector applyRadialDeadzone(double x, double y, double deadzone) {
    const double dz = std::clamp(deadzone, 0.0, 0.95);
    const double magnitude = std::hypot(x, y);
    if (!(magnitude > dz) || !std::isfinite(magnitude)) return {};
    const double scaled =
        std::min(1.0, (magnitude - dz) / (1.0 - dz));
    const double factor = scaled / magnitude;
    return {x * factor, y * factor};
}

double applyTriggerDeadzone(double value, double deadzone) {
    const double dz = std::clamp(deadzone, 0.0, 0.95);
    if (!(value > dz) || !std::isfinite(value)) return 0.0;
    return std::min(1.0, (value - dz) / (1.0 - dz));
}

void EvdevParser::reset() {
    const bool wasConnected = state_.connected;
    state_ = State{};
    state_.connected = wasConnected;
    sawAnalogLeftTrigger_ = false;
    sawAnalogRightTrigger_ = false;
    hatX_ = 0;
    hatY_ = 0;
}

void EvdevParser::syncDpadFromHat() {
    // Hat axes only drive the D-pad buttons they assert; a
    // BTN_DPAD_* press on a pad that also has a centred hat must
    // not be cleared by the hat's last value, so hat and buttons
    // are OR-ed via separate storage: the hat contributes here,
    // and applyEvent re-derives the merged state. To keep that
    // simple the hat state is folded in on every event below.
    state_.buttons[static_cast<std::size_t>(Button::DpadLeft)] =
        state_.buttons[static_cast<std::size_t>(Button::DpadLeft)] ||
        hatX_ < 0;
    state_.buttons[static_cast<std::size_t>(Button::DpadRight)] =
        state_.buttons[static_cast<std::size_t>(Button::DpadRight)] ||
        hatX_ > 0;
    state_.buttons[static_cast<std::size_t>(Button::DpadUp)] =
        state_.buttons[static_cast<std::size_t>(Button::DpadUp)] ||
        hatY_ < 0;
    state_.buttons[static_cast<std::size_t>(Button::DpadDown)] =
        state_.buttons[static_cast<std::size_t>(Button::DpadDown)] ||
        hatY_ > 0;
}

void EvdevParser::applyEvent(std::uint16_t type, std::uint16_t code,
                             std::int32_t value) {
    if (type == kEvAbs) {
        switch (code) {
            case kAbsX:
                state_.leftX = normaliseCentred(value, ranges_.leftX);
                break;
            case kAbsY:
                state_.leftY = normaliseCentred(value, ranges_.leftY);
                break;
            case kAbsRx:
                state_.rightX = normaliseCentred(value, ranges_.rightX);
                break;
            case kAbsRy:
                state_.rightY = normaliseCentred(value, ranges_.rightY);
                break;
            case kAbsZ:
                sawAnalogLeftTrigger_ = true;
                state_.leftTrigger =
                    normaliseTrigger(value, ranges_.leftTrigger);
                break;
            case kAbsRz:
                sawAnalogRightTrigger_ = true;
                state_.rightTrigger =
                    normaliseTrigger(value, ranges_.rightTrigger);
                break;
            case kAbsHat0X: {
                const double v = normaliseCentred(value, ranges_.hatX);
                // Clear the previous hat contribution before
                // applying the new one (button-sourced D-pad
                // presses are tracked by their own events; a pad
                // reporting both for the same press still ends
                // released when either source releases, which is
                // the safe failure direction).
                if (hatX_ < 0)
                    state_.buttons[static_cast<std::size_t>(
                        Button::DpadLeft)] = false;
                if (hatX_ > 0)
                    state_.buttons[static_cast<std::size_t>(
                        Button::DpadRight)] = false;
                hatX_ = (v < -0.5) ? -1 : (v > 0.5) ? 1 : 0;
                syncDpadFromHat();
                break;
            }
            case kAbsHat0Y: {
                const double v = normaliseCentred(value, ranges_.hatY);
                if (hatY_ < 0)
                    state_.buttons[static_cast<std::size_t>(
                        Button::DpadUp)] = false;
                if (hatY_ > 0)
                    state_.buttons[static_cast<std::size_t>(
                        Button::DpadDown)] = false;
                hatY_ = (v < -0.5) ? -1 : (v > 0.5) ? 1 : 0;
                syncDpadFromHat();
                break;
            }
            default:
                break;  // other axes (gyro, touchpad, ...) ignored
        }
        return;
    }
    if (type != kEvKey) return;  // EV_SYN etc.: no state change
    if (value == 2) return;      // kernel autorepeat: not an edge
    const bool down = value != 0;
    auto setButton = [this, down](Button b) {
        state_.buttons[static_cast<std::size_t>(b)] = down;
    };
    switch (code) {
        case kBtnSouth: setButton(Button::A); break;
        case kBtnEast: setButton(Button::B); break;
        case kBtnWest: setButton(Button::X); break;
        case kBtnNorth: setButton(Button::Y); break;
        case kBtnTl: setButton(Button::LeftBumper); break;
        case kBtnTr: setButton(Button::RightBumper); break;
        case kBtnSelect: setButton(Button::Select); break;
        case kBtnStart: setButton(Button::Start); break;
        case kBtnThumbL: setButton(Button::LeftStick); break;
        case kBtnThumbR: setButton(Button::RightStick); break;
        case kBtnDpadUp: setButton(Button::DpadUp); break;
        case kBtnDpadDown: setButton(Button::DpadDown); break;
        case kBtnDpadLeft: setButton(Button::DpadLeft); break;
        case kBtnDpadRight: setButton(Button::DpadRight); break;
        case kBtnTl2:
            if (!sawAnalogLeftTrigger_)
                state_.leftTrigger = down ? 1.0 : 0.0;
            break;
        case kBtnTr2:
            if (!sawAnalogRightTrigger_)
                state_.rightTrigger = down ? 1.0 : 0.0;
            break;
        default:
            break;  // Guide/Steam button, back buttons, keys: unused
    }
}

const char* actionName(Action action) {
    switch (action) {
        case Action::Follow: return "Follow";
        case Action::Back: return "Back";
        case Action::ToggleMoons: return "ToggleMoons";
        case Action::ToggleTrails: return "ToggleTrails";
        case Action::PreviousBody: return "PreviousBody";
        case Action::NextBody: return "NextBody";
        case Action::PauseResume: return "PauseResume";
        case Action::CycleCameraMode: return "CycleCameraMode";
        case Action::ResetZoom: return "ResetZoom";
        case Action::ResetPan: return "ResetPan";
        case Action::MenuUp: return "MenuUp";
        case Action::MenuDown: return "MenuDown";
        case Action::MenuLeft: return "MenuLeft";
        case Action::MenuRight: return "MenuRight";
    }
    return "?";
}

Intent computeIntent(const State& state, double stickDeadzone) {
    Intent intent;
    if (!state.connected) return intent;
    const StickVector left =
        applyRadialDeadzone(state.leftX, state.leftY, stickDeadzone);
    const StickVector right =
        applyRadialDeadzone(state.rightX, state.rightY, stickDeadzone);
    // Left stick orbits: push right to swing the camera right
    // around the target, push up (negative Y) to raise it.
    intent.orbitYawRadPerSecond = left.x * kOrbitRateRadPerSecond;
    intent.orbitPitchRadPerSecond = -left.y * kOrbitRateRadPerSecond;
    // Right stick pans the target in the camera plane: push right
    // to move the view right, push up to move it up.
    intent.panRightFractionPerSecond =
        right.x * kPanRateFractionPerSecond;
    intent.panUpFractionPerSecond =
        -right.y * kPanRateFractionPerSecond;
    // Triggers zoom: RT in, LT out, analog and opposed.
    intent.zoomLogPerSecond =
        (applyTriggerDeadzone(state.rightTrigger) -
         applyTriggerDeadzone(state.leftTrigger)) *
        kZoomRatePerSecond;
    return intent;
}

std::vector<Action> ActionTracker::poll(const State& state,
                                        double nowSeconds) {
    std::vector<Action> fired;
    if (!state.connected) {
        reset();
        return fired;
    }
    for (std::size_t i = 0;
         i < static_cast<std::size_t>(Button::Count); ++i) {
        const Button button = static_cast<Button>(i);
        ButtonHistory& h = history_[i];
        const bool down = state.buttons[i];
        if (down && !h.wasDown) {
            fired.push_back(actionFor(button));
            h.downSince = nowSeconds;
            h.nextRepeat = nowSeconds + kRepeatDelaySeconds;
        } else if (down && repeats(button) &&
                   nowSeconds >= h.nextRepeat) {
            fired.push_back(actionFor(button));
            // Advance by whole intervals so a long frame does not
            // produce a burst of catch-up repeats.
            do {
                h.nextRepeat += kRepeatIntervalSeconds;
            } while (h.nextRepeat <= nowSeconds);
        }
        h.wasDown = down;
    }
    return fired;
}

void ActionTracker::reset() { history_ = {}; }

bool looksLikeGamepadName(const std::string& name) {
    const std::string n = lower(name);
    for (const char* needle :
         {"steam deck", "x-box", "xbox", "gamepad", "controller",
          "dualshock", "dualsense", "wireless controller",
          "8bitdo", "pro controller"}) {
        if (n.find(needle) != std::string::npos) return true;
    }
    return false;
}

int chooseDevice(const std::vector<DeviceCandidate>& candidates) {
    int best = -1;
    int bestScore = -1;
    for (int i = 0; i < static_cast<int>(candidates.size()); ++i) {
        const DeviceCandidate& c = candidates[static_cast<std::size_t>(i)];
        if (!c.accessible || !c.hasSouthButton || !c.hasLeftStick) {
            continue;
        }
        int score = 0;
        if (looksLikeGamepadName(c.name)) score += 4;
        if (c.hasStartButton) score += 1;
        if (score > bestScore ||
            (score == bestScore && best >= 0 &&
             c.path < candidates[static_cast<std::size_t>(best)].path)) {
            best = i;
            bestScore = score;
        }
    }
    return best;
}

}  // namespace gamepad
