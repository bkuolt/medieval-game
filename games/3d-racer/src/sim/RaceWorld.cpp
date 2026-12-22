/**
 * @file RaceWorld.cpp
 * @brief Deterministic simulation world implementation with zero-allocation ResetRace().
 */
#include "sim/RaceWorld.hpp"

namespace racer::sim {

bgl::core::Result<void> RaceWorld::Initialize(const CarConfig& carCfg, const TrackDef& trackDef, int32_t totalLaps) {
    carConfig_ = carCfg;
    trackDef_ = trackDef;
    totalLaps_ = totalLaps;

    if (auto res = track_.Build(trackDef_.controlPoints, trackDef_.boostPads); !res) {
        return res;
    }

    events_.reserve(64);
    ResetRace();
    return {};
}

void RaceWorld::ResetRace() noexcept {
    events_.clear();
    car_.Reset(carConfig_, track_, 2.0f);
    prevCarState_ = car_.GetState();
    session_.Reset(trackDef_.sectors, totalLaps_);
}

void RaceWorld::Step(float dt, const CarControlInput& input) {
    prevCarState_ = car_.GetState();
    const float prevS{prevCarState_.s};
    car_.Step(dt, input, track_, session_.AreControlsLocked(), events_);
    session_.Step(dt, prevS, car_.GetState(), input, track_, car_, events_);
}

} // namespace racer::sim
