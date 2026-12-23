/**
 * @file HapticMixer.cpp
 * @brief Throttled 20 Hz gamepad rumble combining curb pulses, drift slip, wall scrape, and impact peaks.
 */
#include "app/HapticMixer.hpp"
#include <algorithm>
#include <cmath>

namespace racer::app {

void HapticMixer::Reset() noexcept {
    sendTimerSec_ = 0.0f;
    curbPulsePhase_ = 0.0f;
    oneShotTimerSec_ = 0.0f;
    oneShotLow_ = 0.0f;
    oneShotHigh_ = 0.0f;
}

void HapticMixer::Update(bgl::core::Gamepad& gamepad, const sim::ArcadeCarState& car,
                         std::span<const sim::SimEvent> events, float dt) noexcept {
    if (!gamepad.GetState().connected) {
        return;
    }

    for (const auto& ev : events) {
        switch (ev.type) {
        case sim::SimEventType::StartBoost:
        case sim::SimEventType::BoostIgnite:
            oneShotLow_ = std::max(oneShotLow_, 0.65f);
            oneShotHigh_ = std::max(oneShotHigh_, 0.80f);
            oneShotTimerSec_ = std::max(oneShotTimerSec_, 0.10f);
            break;
        case sim::SimEventType::BoostPad:
        case sim::SimEventType::ExitBoost:
            oneShotLow_ = std::max(oneShotLow_, 0.45f);
            oneShotHigh_ = std::max(oneShotHigh_, 0.55f);
            oneShotTimerSec_ = std::max(oneShotTimerSec_, 0.08f);
            break;
        case sim::SimEventType::WallHardImpact:
            oneShotLow_ = 0.95f;
            oneShotHigh_ = 0.85f;
            oneShotTimerSec_ = 0.14f;
            break;
        case sim::SimEventType::AirborneLand:
            oneShotLow_ = std::max(oneShotLow_, 0.72f);
            oneShotHigh_ = std::max(oneShotHigh_, 0.42f);
            oneShotTimerSec_ = std::max(oneShotTimerSec_, 0.12f);
            break;
        case sim::SimEventType::PuddleSplash:
            oneShotLow_ = std::max(oneShotLow_, 0.30f);
            oneShotHigh_ = std::max(oneShotHigh_, 0.48f);
            oneShotTimerSec_ = std::max(oneShotTimerSec_, 0.09f);
            break;
        default:
            break;
        }
    }

    if (oneShotTimerSec_ > 0.0f) {
        oneShotTimerSec_ = std::max(0.0f, oneShotTimerSec_ - dt);
        if (oneShotTimerSec_ <= 0.0f) {
            oneShotLow_ = 0.0f;
            oneShotHigh_ = 0.0f;
        }
    }

    sendTimerSec_ += dt;
    if (sendTimerSec_ < 0.05f) { // 20 Hz HID throttle
        return;
    }
    sendTimerSec_ = 0.0f;

    float low{oneShotLow_};
    float high{oneShotHigh_};

    if (car.onCurb && car.speedKmh > 25.0f) {
        curbPulsePhase_ += 18.0f * 0.05f;
        const float pulse{0.5f + 0.5f * std::sin(curbPulsePhase_ * 6.2831853f)};
        low = std::max(low, 0.28f * pulse);
        high = std::max(high, 0.18f * pulse);
    } else if (!car.isAirborne && std::abs(car.d) > 6.7f && car.speedKmh > 30.0f) {
        // Off-track gravel/shoulder surface texture rumble (Beta-15)
        const float spd01{std::clamp(car.speedKmh / 160.0f, 0.0f, 1.0f)};
        low = std::max(low, 0.14f + 0.18f * spd01);
        high = std::max(high, 0.22f + 0.24f * spd01);
    }

    if (car.driftState == sim::DriftState::ActiveDrift) {
        const float slip01{std::clamp(std::abs(car.slipAngleDeg) / 40.0f, 0.0f, 1.0f)};
        low = std::max(low, 0.16f + 0.24f * slip01);
        high = std::max(high, 0.10f + 0.18f * slip01);
    }

    if (car.inWallSlide) {
        low = std::max(low, 0.35f);
        high = std::max(high, 0.42f);
    }

    if (car.boostActive) {
        low = std::max(low, 0.18f);
        high = std::max(high, 0.24f);
    }

    if (low > 0.01f || high > 0.01f) {
        gamepad.Rumble(std::clamp(low, 0.0f, 1.0f), std::clamp(high, 0.0f, 1.0f), 75u);
    }
}

} // namespace racer::app
