/**
 * @file RaceWorld.hpp
 * @brief Top-level deterministic pure-C++ simulation world owning TrackSpline, ArcadeCar, RaceSession, and event queue.
 */
#ifndef RACER_SIM_RACEWORLD_HPP
#define RACER_SIM_RACEWORLD_HPP

#include "core/Types.hpp"
#include "sim/ArcadeCar.hpp"
#include "sim/RaceSession.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <span>
#include <vector>

namespace racer::sim {

class RaceWorld {
public:
    bgl::core::Result<void> Initialize(const CarConfig& carCfg, const TrackDef& trackDef, int32_t totalLaps = 3);

    /// Zero-allocation in-place reset back to countdown at s = 2.0 m.
    void ResetRace() noexcept;

    void Step(float dt, const CarControlInput& input);

    void UpdateCarConfig(const CarConfig& carCfg) noexcept {
        carConfig_ = carCfg;
        car_.SetConfig(carCfg);
    }

    [[nodiscard]] const CarConfig& GetCarConfig() const noexcept { return carConfig_; }
    [[nodiscard]] const TrackDef& GetTrackDef() const noexcept { return trackDef_; }
    [[nodiscard]] const TrackSpline& GetTrack() const noexcept { return track_; }
    [[nodiscard]] const ArcadeCarState& GetCarState() const noexcept { return car_.GetState(); }
    [[nodiscard]] const ArcadeCarState& GetPrevCarState() const noexcept { return prevCarState_; }
    [[nodiscard]] const RaceSessionState& GetSessionState() const noexcept { return session_.GetState(); }
    [[nodiscard]] std::span<const SimEvent> GetLastEvents() const noexcept { return events_; }
    void ClearEvents() noexcept { events_.clear(); }

private:
    CarConfig carConfig_{};
    TrackDef trackDef_{};
    TrackSpline track_{};
    ArcadeCar car_{};
    ArcadeCarState prevCarState_{};
    RaceSession session_{};
    int32_t totalLaps_{3};
    std::vector<SimEvent> events_{};
};

} // namespace racer::sim

#endif // RACER_SIM_RACEWORLD_HPP
