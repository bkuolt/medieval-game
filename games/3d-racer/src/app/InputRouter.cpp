/**
 * @file InputRouter.cpp
 * @brief Keyboard + Gamepad input shaping, steering ramps, and substep edge latching.
 */
#include "app/InputRouter.hpp"
#include "core/Log.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string_view>

namespace racer::app {

namespace {

[[nodiscard]] bgl::Key ParseKeyName(std::string_view name) noexcept {
    if (name == "A")
        return bgl::Key::A;
    if (name == "D")
        return bgl::Key::D;
    if (name == "W")
        return bgl::Key::W;
    if (name == "S")
        return bgl::Key::S;
    if (name == "C")
        return bgl::Key::C;
    if (name == "R")
        return bgl::Key::R;
    if (name == "Left")
        return bgl::Key::Left;
    if (name == "Right")
        return bgl::Key::Right;
    if (name == "Up")
        return bgl::Key::Up;
    if (name == "Down")
        return bgl::Key::Down;
    if (name == "Space")
        return bgl::Key::Space;
    if (name == "LeftShift")
        return bgl::Key::LeftShift;
    if (name == "RightShift")
        return bgl::Key::RightShift;
    if (name == "Backspace")
        return bgl::Key::Backspace;
    if (name == "Tab")
        return bgl::Key::Tab;
    if (name == "P")
        return bgl::Key::P;
    if (name == "E")
        return bgl::Key::E;
    if (name == "Q")
        return bgl::Key::Q;
    if (name == "Escape")
        return bgl::Key::Escape;
    return bgl::Key::Unknown;
}

void ParseKeyList(const nlohmann::json& obj, const char* field, std::vector<bgl::Key>& out) {
    if (!obj.contains(field) || !obj.at(field).is_array()) {
        return;
    }
    std::vector<bgl::Key> parsed{};
    for (const auto& entry : obj.at(field)) {
        if (entry.is_string()) {
            const bgl::Key k{ParseKeyName(entry.get<std::string>())};
            if (k != bgl::Key::Unknown) {
                parsed.push_back(k);
            }
        }
    }
    if (!parsed.empty()) {
        out = std::move(parsed);
    }
}

} // namespace

void InputRouter::LoadConfig(const std::filesystem::path& path) {
    std::ifstream ifs{path};
    if (!ifs.is_open()) {
        BGL_LOG_WARN("controls.json not found at '{}'; using default Arrow+WASD+Gamepad bindings.", path.string());
        return;
    }
    try {
        nlohmann::json j;
        ifs >> j;
        if (j.contains("keyboard")) {
            const auto& kb = j.at("keyboard");
            ParseKeyList(kb, "steerLeft", config_.steerLeft);
            ParseKeyList(kb, "steerRight", config_.steerRight);
            ParseKeyList(kb, "throttle", config_.throttle);
            ParseKeyList(kb, "brake", config_.brake);
            ParseKeyList(kb, "drift", config_.drift);
            ParseKeyList(kb, "boost", config_.boost);
            ParseKeyList(kb, "lookBack", config_.lookBack);
            ParseKeyList(kb, "respawn", config_.respawn);
            ParseKeyList(kb, "restart", config_.restart);
            ParseKeyList(kb, "pause", config_.pause);
            ParseKeyList(kb, "shiftUp", config_.shiftUp);
            ParseKeyList(kb, "shiftDown", config_.shiftDown);
        }
        if (j.contains("gamepad")) {
            const auto& gp = j.at("gamepad");
            config_.steeringDeadzone = std::clamp(gp.value("steeringDeadzone", config_.steeringDeadzone), 0.0f, 0.45f);
            config_.steeringExpo = std::clamp(gp.value("steeringExpo", config_.steeringExpo), 1.0f, 3.0f);
            config_.triggerDeadzone = std::clamp(gp.value("triggerDeadzone", config_.triggerDeadzone), 0.0f, 0.40f);
            config_.brakeTapThreshold =
                std::clamp(gp.value("brakeTapThreshold", config_.brakeTapThreshold), 0.1f, 0.9f);
        }
    } catch (const std::exception& e) {
        BGL_LOG_WARN("Failed parsing controls.json ({}); keeping defaults.", e.what());
    }
}

void InputRouter::ResetTransientInput() noexcept {
    kbSteerValue_ = 0.0f;
    kbThrottleValue_ = 0.0f;
    kbBrakeValue_ = 0.0f;
    rawKbThrottle_ = 0.0f;
    rawKbBrake_ = 0.0f;
    padThrottle_ = 0.0f;
    padBrake_ = 0.0f;
    smoothedPadSteer_ = 0.0f;
    padSteer_ = 0.0f;
    hasPadSteer_ = false;
    heldDrift_ = false;
    heldBoost_ = false;
    heldLookBack_ = false;
    heldRespawn_ = false;
    prevPadBrakeAbove_ = false;
    driftPressedLatch_ = false;
    brakeTappedLatch_ = false;
    shiftUpLatch_ = false;
    shiftDownLatch_ = false;
    boostBufferSec_ = 0.0f;
}

bool InputRouter::IsAnyKeyDown(const std::vector<bgl::Key>& keys) const noexcept {
    for (const bgl::Key k : keys) {
        if (bgl::Input::IsKeyDown(k)) {
            return true;
        }
    }
    return false;
}

bool InputRouter::IsAnyKeyPressed(const std::vector<bgl::Key>& keys) const noexcept {
    for (const bgl::Key k : keys) {
        if (bgl::Input::IsKeyPressed(k)) {
            return true;
        }
    }
    return false;
}

void InputRouter::LatchFrameInputs(float frameDt, const bgl::core::Gamepad& gamepad, bool uiCapturesKeyboard) noexcept {
    using GB = bgl::core::GamepadButton;

    if (boostBufferSec_ > 0.0f) {
        boostBufferSec_ = std::max(0.0f, boostBufferSec_ - std::max(0.0f, frameDt));
    }

    if (gamepad.JustDisconnected()) {
        ResetTransientInput();
        pauseLatch_ = true;
        return;
    }

    uiBlocked_ = uiCapturesKeyboard;
    if (uiBlocked_) {
        ResetTransientInput();
        if (gamepad.IsButtonPressed(GB::Start)) {
            pauseLatch_ = true;
        }
        return;
    }

    if (IsAnyKeyPressed(config_.pause) || gamepad.IsButtonPressed(GB::Start)) {
        pauseLatch_ = true;
    }

    const auto& pad{gamepad.GetState()};
    const bool padComboRestart{pad.connected && pad.leftStickBtn && pad.rightStickBtn};
    if (IsAnyKeyPressed(config_.restart) || padComboRestart) {
        restartLatch_ = true;
    }

    // Continuous axes (keep analog gamepad triggers separate from digital keyboard keys for smooth ramping)
    rawKbThrottle_ = IsAnyKeyDown(config_.throttle) ? 1.0f : 0.0f;
    rawKbBrake_ = IsAnyKeyDown(config_.brake) ? 1.0f : 0.0f;
    padThrottle_ = 0.0f;
    padBrake_ = 0.0f;
    padSteer_ = 0.0f;
    hasPadSteer_ = false;
    if (pad.connected) {
        padThrottle_ = bgl::core::Gamepad::ApplyAxisDeadzone(pad.rightTrigger, config_.triggerDeadzone);
        padBrake_ = bgl::core::Gamepad::ApplyAxisDeadzone(pad.leftTrigger, config_.triggerDeadzone);
        padSteer_ =
            bgl::core::Gamepad::ApplySteeringCurve(pad.leftStick.x, config_.steeringDeadzone, config_.steeringExpo);
        if (std::abs(padSteer_) > 1e-4f) {
            hasPadSteer_ = true;
        } else if (gamepad.IsButtonDown(GB::DpadLeft)) {
            padSteer_ = -1.0f;
            hasPadSteer_ = true;
        } else if (gamepad.IsButtonDown(GB::DpadRight)) {
            padSteer_ = 1.0f;
            hasPadSteer_ = true;
        }
    }

    // Held states
    heldDrift_ = IsAnyKeyDown(config_.drift) ||
                 (pad.connected && (gamepad.IsButtonDown(GB::LeftShoulder) || gamepad.IsButtonDown(GB::West)));
    heldBoost_ = IsAnyKeyDown(config_.boost) ||
                 (pad.connected && (gamepad.IsButtonDown(GB::RightShoulder) || gamepad.IsButtonDown(GB::South)));
    heldLookBack_ = IsAnyKeyDown(config_.lookBack) || (pad.connected && gamepad.IsButtonDown(GB::North));
    heldRespawn_ = IsAnyKeyDown(config_.respawn) || (pad.connected && gamepad.IsButtonDown(GB::East));

    // Edge latches
    if (IsAnyKeyPressed(config_.drift) ||
        (pad.connected && (gamepad.IsButtonPressed(GB::LeftShoulder) || gamepad.IsButtonPressed(GB::West)))) {
        driftPressedLatch_ = true;
    }

    const bool padBrakeAbove{padBrake_ >= config_.brakeTapThreshold};
    if (IsAnyKeyPressed(config_.brake) || (padBrakeAbove && !prevPadBrakeAbove_)) {
        brakeTappedLatch_ = true;
    }
    prevPadBrakeAbove_ = padBrakeAbove;

    if (IsAnyKeyPressed(config_.boost) ||
        (pad.connected && (gamepad.IsButtonPressed(GB::RightShoulder) || gamepad.IsButtonPressed(GB::South)))) {
        boostBufferSec_ = 0.10f;
    }
    if (IsAnyKeyPressed(config_.shiftUp)) {
        shiftUpLatch_ = true;
    }
    if (IsAnyKeyPressed(config_.shiftDown)) {
        shiftDownLatch_ = true;
    }
}

sim::CarControlInput InputRouter::ConsumeSubstepInput(float substepDt) noexcept {
    sim::CarControlInput out{};
    if (uiBlocked_) {
        return out;
    }

    const float rawKbTarget{(IsAnyKeyDown(config_.steerRight) ? 1.0f : 0.0f) -
                            (IsAnyKeyDown(config_.steerLeft) ? 1.0f : 0.0f)};
    const float safeDt{std::clamp(substepDt, 0.0005f, 0.05f)};
    const float speed01{std::clamp(currentSpeedKmh_ / 240.0f, 0.0f, 1.0f)};
    const bool counterSteering{(rawKbTarget * kbSteerValue_) < -0.05f};

    if (std::abs(rawKbTarget) < 0.01f) {
        const float recenterRate{glm::mix(14.0f, 11.0f, speed01)};
        kbSteerValue_ *= std::exp(-recenterRate * safeDt);
        if (std::abs(kbSteerValue_) < 0.003f) {
            kbSteerValue_ = 0.0f;
        }
    } else {
        // Precise initial bite near center, controlled ramp at high speed, instant countersteer in drift
        const float baseRate{glm::mix(9.5f, 5.8f, speed01)};
        const float nearZeroBoost{(std::abs(kbSteerValue_) < 0.25f) ? 1.55f : 1.0f};
        const float rate{counterSteering ? 20.0f : (baseRate * nearZeroBoost)};
        kbSteerValue_ += (rawKbTarget - kbSteerValue_) * (1.0f - std::exp(-rate * safeDt));
    }

    // Anti-bounce critical low-pass (~30 ms) on analog gamepad stick
    const float padTarget{hasPadSteer_ ? padSteer_ : 0.0f};
    smoothedPadSteer_ += (padTarget - smoothedPadSteer_) * (1.0f - std::exp(-34.0f * safeDt));
    if (std::abs(smoothedPadSteer_) < 0.002f && !hasPadSteer_) {
        smoothedPadSteer_ = 0.0f;
    }

    // Soft 45 ms ramp on digital keyboard throttle & brake (analog triggers pass directly)
    const float pedalAlpha{1.0f - std::exp(-25.0f * safeDt)};
    kbThrottleValue_ += (rawKbThrottle_ - kbThrottleValue_) * pedalAlpha;
    kbBrakeValue_ += (rawKbBrake_ - kbBrakeValue_) * pedalAlpha;
    if (kbThrottleValue_ < 0.003f && rawKbThrottle_ < 0.01f) kbThrottleValue_ = 0.0f;
    if (kbBrakeValue_ < 0.003f && rawKbBrake_ < 0.01f) kbBrakeValue_ = 0.0f;

    out.steer = hasPadSteer_ ? smoothedPadSteer_ : kbSteerValue_;
    out.throttle = std::max(kbThrottleValue_, padThrottle_);
    out.brake = std::max(kbBrakeValue_, padBrake_);
    out.driftHeld = heldDrift_;
    out.driftPressed = driftPressedLatch_;
    out.brakeTapped = brakeTappedLatch_;
    out.boostPressed = (boostBufferSec_ > 0.0f);
    out.boostHeld = heldBoost_;
    out.lookBack = heldLookBack_;
    out.respawnHeld = heldRespawn_;
    out.shiftUpPressed = shiftUpLatch_;
    out.shiftDownPressed = shiftDownLatch_;

    driftPressedLatch_ = false;
    brakeTappedLatch_ = false;
    shiftUpLatch_ = false;
    shiftDownLatch_ = false;
    if (out.boostPressed) {
        boostBufferSec_ = 0.0f;
    }

    return out;
}

} // namespace racer::app
