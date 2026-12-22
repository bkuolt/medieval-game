/**
 * @file RaceSession.hpp
 * @brief Time-Trial race state machine: 2.7 s countdown, Start-Boost window, sub-tick sector/lap gates, Wrong-Way.
 */
#ifndef RACER_SIM_RACESESSION_HPP
#define RACER_SIM_RACESESSION_HPP

#include "sim/ArcadeCar.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <array>
#include <vector>

namespace racer::sim {

class RaceSession {
public:
    void Reset(const std::array<float, 2>& sectorFractions, int32_t totalLaps = 3) noexcept;

    void Step(float dt, float prevS, const ArcadeCarState& carState, const CarControlInput& input,
              const TrackSpline& track, ArcadeCar& car, std::vector<SimEvent>& outEvents);

    [[nodiscard]] const RaceSessionState& GetState() const noexcept { return state_; }
    [[nodiscard]] bool AreControlsLocked() const noexcept { return state_.phase == RacePhase::Countdown; }
    void SetRacePosition(int32_t pos, int32_t total) noexcept {
        state_.racePosition = pos;
        state_.totalRacers = total;
    }

private:
    std::array<float, 2> sectorFractions_{0.33f, 0.66f};
    RaceSessionState state_{};
};

} // namespace racer::sim

#endif // RACER_SIM_RACESESSION_HPP
