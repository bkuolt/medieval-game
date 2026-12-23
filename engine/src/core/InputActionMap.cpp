/**
 * @file InputActionMap.cpp
 * @brief Implementation of key-name lookup and action/axis mapping with digital smoothing and input buffering.
 */
#include "core/InputActionMap.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace bgl::core {

namespace {

struct KeyNamePair {
    std::string_view name;
    Key key;
};

constexpr auto kKeyNames = std::to_array<KeyNamePair>({
    {"A", Key::A},
    {"B", Key::B},
    {"C", Key::C},
    {"D", Key::D},
    {"E", Key::E},
    {"F", Key::F},
    {"G", Key::G},
    {"H", Key::H},
    {"I", Key::I},
    {"J", Key::J},
    {"K", Key::K},
    {"L", Key::L},
    {"M", Key::M},
    {"N", Key::N},
    {"O", Key::O},
    {"P", Key::P},
    {"Q", Key::Q},
    {"R", Key::R},
    {"S", Key::S},
    {"T", Key::T},
    {"U", Key::U},
    {"V", Key::V},
    {"W", Key::W},
    {"X", Key::X},
    {"Y", Key::Y},
    {"Z", Key::Z},
    {"0", Key::Num0},
    {"Num0", Key::Num0},
    {"1", Key::Num1},
    {"Num1", Key::Num1},
    {"2", Key::Num2},
    {"Num2", Key::Num2},
    {"3", Key::Num3},
    {"Num3", Key::Num3},
    {"4", Key::Num4},
    {"Num4", Key::Num4},
    {"5", Key::Num5},
    {"Num5", Key::Num5},
    {"6", Key::Num6},
    {"Num6", Key::Num6},
    {"7", Key::Num7},
    {"Num7", Key::Num7},
    {"8", Key::Num8},
    {"Num8", Key::Num8},
    {"9", Key::Num9},
    {"Num9", Key::Num9},
    {"Space", Key::Space},
    {"Enter", Key::Enter},
    {"Return", Key::Enter},
    {"Escape", Key::Escape},
    {"Tab", Key::Tab},
    {"Backspace", Key::Backspace},
    {"LeftShift", Key::LeftShift},
    {"LShift", Key::LeftShift},
    {"RightShift", Key::RightShift},
    {"RShift", Key::RightShift},
    {"LeftCtrl", Key::LeftCtrl},
    {"LCtrl", Key::LeftCtrl},
    {"RightCtrl", Key::RightCtrl},
    {"RCtrl", Key::RightCtrl},
    {"LeftAlt", Key::LeftAlt},
    {"RightAlt", Key::RightAlt},
    {"Up", Key::Up},
    {"Down", Key::Down},
    {"Left", Key::Left},
    {"Right", Key::Right},
    {"F1", Key::F1},
    {"F2", Key::F2},
    {"F3", Key::F3},
    {"F4", Key::F4},
    {"F5", Key::F5},
    {"F6", Key::F6},
    {"F7", Key::F7},
    {"F8", Key::F8},
    {"F9", Key::F9},
    {"F10", Key::F10},
    {"F11", Key::F11},
    {"F12", Key::F12},
    {"Comma", Key::Comma},
    {"Period", Key::Period},
    {"Slash", Key::Slash},
    {"Minus", Key::Minus},
    {"Equal", Key::Equal},
    {"Grave", Key::Grave},
    {"KpEnter", Key::KpEnter},
    {"LeftBracket", Key::LeftBracket},
    {"RightBracket", Key::RightBracket},
    {"Semicolon", Key::Semicolon},
    {"Apostrophe", Key::Apostrophe},
    {"KpPlus", Key::KpPlus},
    {"KpMinus", Key::KpMinus},
});

[[nodiscard]] float ReadPadAxis(const Gamepad& pad, GamepadAxisSource src, float deadzone, float expo) noexcept {
    const auto& st{pad.GetState()};
    if (!st.connected) {
        return 0.0f;
    }
    switch (src) {
    case GamepadAxisSource::LeftX:
        return Gamepad::ApplySteeringCurve(st.leftStick.x, deadzone, expo);
    case GamepadAxisSource::LeftY:
        return Gamepad::ApplySteeringCurve(st.leftStick.y, deadzone, expo);
    case GamepadAxisSource::RightX:
        return Gamepad::ApplySteeringCurve(st.rightStick.x, deadzone, expo);
    case GamepadAxisSource::RightY:
        return Gamepad::ApplySteeringCurve(st.rightStick.y, deadzone, expo);
    case GamepadAxisSource::LeftTrigger:
        return Gamepad::ApplyAxisDeadzone(st.leftTrigger, deadzone);
    case GamepadAxisSource::RightTrigger:
        return Gamepad::ApplyAxisDeadzone(st.rightTrigger, deadzone);
    case GamepadAxisSource::TriggerDiff:
        return Gamepad::ApplyAxisDeadzone(st.rightTrigger, deadzone) -
               Gamepad::ApplyAxisDeadzone(st.leftTrigger, deadzone);
    case GamepadAxisSource::None:
    default:
        return 0.0f;
    }
}

} // namespace

std::optional<Key> KeyFromName(std::string_view name) noexcept {
    for (const auto& entry : kKeyNames) {
        if (entry.name == name) {
            return entry.key;
        }
    }
    return std::nullopt;
}

std::string_view NameFromKey(Key key) noexcept {
    for (const auto& entry : kKeyNames) {
        if (entry.key == key) {
            return entry.name;
        }
    }
    return "Unknown";
}

void InputActionMap::BindAction(std::string name, std::vector<Key> keys, std::vector<GamepadButton> gamepadButtons) {
    actions_[std::move(name)] = ActionBinding{
        .keys = std::move(keys),
        .gamepadButtons = std::move(gamepadButtons),
    };
}

void InputActionMap::BindAxis(std::string name, std::vector<Key> negKeys, std::vector<Key> posKeys,
                              GamepadAxisSource padSource, float deadzone, float expo, float rampUpPerSec,
                              float rampDownPerSec) {
    axes_[std::move(name)] = AxisBinding{
        .negKeys = std::move(negKeys),
        .posKeys = std::move(posKeys),
        .padSource = padSource,
        .deadzone = deadzone,
        .expo = expo,
        .rampUpPerSec = std::max(0.0f, rampUpPerSec),
        .rampDownPerSec = std::max(0.0f, rampDownPerSec),
    };
}

void InputActionMap::Update(float dt, const std::function<bool(Key)>& isKeyDown,
                            const std::function<bool(Key)>& isKeyPressed, const Gamepad* gamepad,
                            bool uiCapturesKeyboard) {
    const float safeDt{(std::isfinite(dt) && dt > 0.0f) ? dt : 0.0f};
    const bool allowKb{!uiCapturesKeyboard && static_cast<bool>(isKeyDown) && static_cast<bool>(isKeyPressed)};
    const bool allowPad{gamepad != nullptr && gamepad->GetState().connected};

    for (auto& [name, act] : actions_) {
        (void)name;
        if (act.bufferTimerSec > 0.0f) {
            act.bufferTimerSec = std::max(0.0f, act.bufferTimerSec - safeDt);
        }
        bool down{false};
        bool pressed{false};
        if (allowKb) {
            for (const Key k : act.keys) {
                down = down || isKeyDown(k);
                pressed = pressed || isKeyPressed(k);
            }
        }
        if (allowPad) {
            for (const GamepadButton b : act.gamepadButtons) {
                down = down || gamepad->IsButtonDown(b);
                pressed = pressed || gamepad->IsButtonPressed(b);
            }
        }
        act.held = down;
        act.pressed = pressed;
    }

    for (auto& [name, ax] : axes_) {
        (void)name;
        float targetKb{0.0f};
        if (allowKb) {
            const bool neg{std::ranges::any_of(ax.negKeys, isKeyDown)};
            const bool pos{std::ranges::any_of(ax.posKeys, isKeyDown)};
            if (pos) targetKb += 1.0f;
            if (neg) targetKb -= 1.0f;
        }
        if (targetKb == 0.0f) {
            if (ax.rampDownPerSec > 0.0f && safeDt > 0.0f) {
                const float step{ax.rampDownPerSec * safeDt};
                if (std::abs(ax.kbValue) <= step) {
                    ax.kbValue = 0.0f;
                } else {
                    ax.kbValue -= std::copysign(step, ax.kbValue);
                }
            } else {
                ax.kbValue = 0.0f;
            }
        } else if (ax.rampUpPerSec > 0.0f && safeDt > 0.0f) {
            const float diff{targetKb - ax.kbValue};
            const float step{ax.rampUpPerSec * safeDt};
            ax.kbValue = (std::abs(diff) <= step) ? targetKb : (ax.kbValue + std::copysign(step, diff));
        } else {
            ax.kbValue = targetKb;
        }

        const float padVal{allowPad ? ReadPadAxis(*gamepad, ax.padSource, ax.deadzone, ax.expo) : 0.0f};
        ax.value = (std::abs(padVal) > std::abs(ax.kbValue)) ? padVal : ax.kbValue;
    }
}

void InputActionMap::TriggerBuffer(std::string_view action, float durationSec) noexcept {
    if (auto it{actions_.find(std::string{action})}; it != actions_.end()) {
        it->second.bufferTimerSec = std::max(it->second.bufferTimerSec, std::max(0.0f, durationSec));
    }
}

bool InputActionMap::ConsumeBuffered(std::string_view action) noexcept {
    if (auto it{actions_.find(std::string{action})}; it != actions_.end()) {
        if (it->second.bufferTimerSec > 0.0f || it->second.pressed) {
            it->second.bufferTimerSec = 0.0f;
            it->second.pressed = false;
            return true;
        }
    }
    return false;
}

bool InputActionMap::IsDown(std::string_view action) const noexcept {
    if (const auto it{actions_.find(std::string{action})}; it != actions_.end()) {
        return it->second.held;
    }
    return false;
}

bool InputActionMap::IsPressed(std::string_view action) const noexcept {
    if (const auto it{actions_.find(std::string{action})}; it != actions_.end()) {
        return it->second.pressed;
    }
    return false;
}

float InputActionMap::GetAxis(std::string_view axis) const noexcept {
    if (const auto it{axes_.find(std::string{axis})}; it != axes_.end()) {
        return it->second.value;
    }
    return 0.0f;
}

void InputActionMap::ResetTransient() noexcept {
    for (auto& [name, act] : actions_) {
        (void)name;
        act.held = false;
        act.pressed = false;
        act.bufferTimerSec = 0.0f;
    }
    for (auto& [name, ax] : axes_) {
        (void)name;
        ax.kbValue = 0.0f;
        ax.value = 0.0f;
    }
}

void InputActionMap::Clear() noexcept {
    actions_.clear();
    axes_.clear();
}

} // namespace bgl::core
