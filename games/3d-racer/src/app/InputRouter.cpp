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
    heldThrottle_ = 0.0f;
    heldBrake_ = 0.0f;
    padSteer_ = 0.0f;
    hasPadSteer_ = false;
    heldDrift_ = false;
    heldBoost_ = false;
    heldLookBack_ = false;
    heldRespawn_ = false;
    prevPadBrakeAbove_ = false;
    driftPressedLatch_ = false;
    brakeTappedLatch_ = false;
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

    // Continuous axes
    const float kbThr{IsAnyKeyDown(config_.throttle) ? 1.0f : 0.0f};
    const float kbBrk{IsAnyKeyDown(config_.brake) ? 1.0f : 0.0f};
    float padThr{0.0f};
    float padBrk{0.0f};
    padSteer_ = 0.0f;
    hasPadSteer_ = false;
    if (pad.connected) {
        padThr = bgl::core::Gamepad::ApplyAxisDeadzone(pad.rightTrigger, config_.triggerDeadzone);
        padBrk = bgl::core::Gamepad::ApplyAxisDeadzone(pad.leftTrigger, config_.triggerDeadzone);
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

    heldThrottle_ = std::max(kbThr, padThr);
    heldBrake_ = std::max(kbBrk, padBrk);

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

    const bool padBrakeAbove{padBrk >= config_.brakeTapThreshold};
    if (IsAnyKeyPressed(config_.brake) || (padBrakeAbove && !prevPadBrakeAbove_)) {
        brakeTappedLatch_ = true;
    }
    prevPadBrakeAbove_ = padBrakeAbove;

    if (IsAnyKeyPressed(config_.boost) ||
        (pad.connected && (gamepad.IsButtonPressed(GB::RightShoulder) || gamepad.IsButtonPressed(GB::South)))) {
        boostBufferSec_ = 0.10f;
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

    if (std::abs(rawKbTarget) < 0.01f) {
        const float recenterAlpha{1.0f - std::exp(-11.0f * safeDt)};
        kbSteerValue_ = kbSteerValue_ * (1.0f - recenterAlpha);
        if (std::abs(kbSteerValue_) < 0.004f) {
            kbSteerValue_ = 0.0f;
        }
    } else {
        const bool counterSteering{(rawKbTarget * kbSteerValue_) < -0.05f};
        // Progressive exponential ramp: nimble near center (5.5), responsive toward lock (10.0), snappy countersteer (15.5)
        const float rate{counterSteering ? 15.5f : (5.5f + 4.5f * std::abs(kbSteerValue_))};
        const float alpha{1.0f - std::exp(-rate * safeDt)};
        kbSteerValue_ = kbSteerValue_ + (rawKbTarget - kbSteerValue_) * alpha;
    }

    out.steer = hasPadSteer_ ? padSteer_ : kbSteerValue_;
    out.throttle = heldThrottle_;
    out.brake = heldBrake_;
    out.driftHeld = heldDrift_;
    out.driftPressed = driftPressedLatch_;
    out.brakeTapped = brakeTappedLatch_;
    out.boostPressed = (boostBufferSec_ > 0.0f);
    out.boostHeld = heldBoost_;
    out.lookBack = heldLookBack_;
    out.respawnHeld = heldRespawn_;

    driftPressedLatch_ = false;
    brakeTappedLatch_ = false;
    if (out.boostPressed) {
        boostBufferSec_ = 0.0f;
    }

    return out;
}

} // namespace racer::app
