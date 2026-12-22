/**
 * @file HapticMixer.hpp
 * @brief 20 Hz throttled DualSense / Gamepad rumble mixer driven by ArcadeCarState and SimEvents.
 */
#ifndef RACER_APP_HAPTICMIXER_HPP
#define RACER_APP_HAPTICMIXER_HPP

#include "core/Gamepad.hpp"
#include "sim/RacerTypes.hpp"
#include <span>

namespace racer::app {

class HapticMixer {
public:
    void Update(bgl::core::Gamepad& gamepad, const sim::ArcadeCarState& car, std::span<const sim::SimEvent> events,
                float dt) noexcept;
    void Reset() noexcept;

private:
    float sendTimerSec_{0.0f};
    float curbPulsePhase_{0.0f};
    float oneShotTimerSec_{0.0f};
    float oneShotLow_{0.0f};
    float oneShotHigh_{0.0f};
};

} // namespace racer::app

#endif // RACER_APP_HAPTICMIXER_HPP
