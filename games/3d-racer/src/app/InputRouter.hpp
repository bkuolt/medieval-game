/**
 * @file InputRouter.hpp
 * @brief Keyboard (Arrow keys + WASD) and Gamepad/DualSense input routing with substep latching and 100 ms buffering.
 */
#ifndef RACER_APP_INPUTROUTER_HPP
#define RACER_APP_INPUTROUTER_HPP

#include "bgl/Input.hpp"
#include "core/Gamepad.hpp"
#include "sim/RacerTypes.hpp"
#include <filesystem>
#include <vector>

namespace racer::app {

struct ControlsConfig {
    std::vector<bgl::Key> steerLeft{bgl::Key::A, bgl::Key::Left};
    std::vector<bgl::Key> steerRight{bgl::Key::D, bgl::Key::Right};
    std::vector<bgl::Key> throttle{bgl::Key::W, bgl::Key::Up};
    std::vector<bgl::Key> brake{bgl::Key::S, bgl::Key::Down};
    std::vector<bgl::Key> drift{bgl::Key::Space};
    std::vector<bgl::Key> boost{bgl::Key::LeftShift, bgl::Key::RightShift};
    std::vector<bgl::Key> lookBack{bgl::Key::C};
    std::vector<bgl::Key> respawn{bgl::Key::Backspace};
    std::vector<bgl::Key> restart{bgl::Key::R};
    std::vector<bgl::Key> pause{bgl::Key::Tab, bgl::Key::P};
    std::vector<bgl::Key> shiftUp{bgl::Key::E};
    std::vector<bgl::Key> shiftDown{bgl::Key::Q};

    float steeringDeadzone{0.12f};
    float steeringExpo{1.40f};
    float triggerDeadzone{0.05f};
    float brakeTapThreshold{0.35f};
};

class InputRouter {
public:
    void LoadConfig(const std::filesystem::path& path);
    void ResetTransientInput() noexcept;

    /// Call once per render frame after SDL events and Gamepad::Update() have been pumped.
    void LatchFrameInputs(float frameDt, const bgl::core::Gamepad& gamepad, bool uiCapturesKeyboard) noexcept;

    /// Update current vehicle speed (km/h) for speed-adaptive keyboard steering curve.
    void SetCurrentSpeedKmh(float speedKmh) noexcept { currentSpeedKmh_ = speedKmh; }

    /// Call once per 120 Hz simulation substep. Consumes latched edge events and ramps keyboard steering.
    [[nodiscard]] sim::CarControlInput ConsumeSubstepInput(float substepDt) noexcept;

    [[nodiscard]] bool ConsumeRestartPressed() noexcept {
        const bool v{restartLatch_};
        restartLatch_ = false;
        return v;
    }

    [[nodiscard]] bool ConsumePausePressed() noexcept {
        const bool v{pauseLatch_};
        pauseLatch_ = false;
        return v;
    }

private:
    [[nodiscard]] bool IsAnyKeyDown(const std::vector<bgl::Key>& keys) const noexcept;
    [[nodiscard]] bool IsAnyKeyPressed(const std::vector<bgl::Key>& keys) const noexcept;

    ControlsConfig config_{};
    float kbSteerValue_{0.0f};
    float kbThrottleValue_{0.0f};
    float kbBrakeValue_{0.0f};
    float rawKbThrottle_{0.0f};
    float rawKbBrake_{0.0f};
    float padThrottle_{0.0f};
    float padBrake_{0.0f};
    float smoothedPadSteer_{0.0f};
    float currentSpeedKmh_{0.0f};
    float padSteer_{0.0f};
    bool hasPadSteer_{false};
    bool heldDrift_{false};
    bool heldBoost_{false};
    bool heldLookBack_{false};
    bool heldRespawn_{false};

    bool prevPadBrakeAbove_{false};
    bool driftPressedLatch_{false};
    bool brakeTappedLatch_{false};
    float boostBufferSec_{0.0f};
    bool shiftUpLatch_{false};
    bool shiftDownLatch_{false};
    bool restartLatch_{false};
    bool pauseLatch_{false};
    bool uiBlocked_{false};
};

} // namespace racer::app

#endif // RACER_APP_INPUTROUTER_HPP
