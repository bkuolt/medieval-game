/**
 * @file RaceWorld.cpp
 * @brief Deterministic simulation world implementation with 5 AI rivals, slipstream, bump, and ghost recording.
 */
#include "sim/RaceWorld.hpp"
#include <algorithm>
#include <cmath>

namespace racer::sim {

bgl::core::Result<void> RaceWorld::Initialize(const CarConfig& carCfg, const TrackDef& trackDef, int32_t totalLaps) {
    carConfig_ = carCfg;
    trackDef_ = trackDef;
    totalLaps_ = totalLaps;

    if (auto res = track_.Build(trackDef_.controlPoints, trackDef_.boostPads); !res) {
        return res;
    }

    events_.reserve(64);
    if (!trackDef_.id.empty()) {
        (void)ghost_.LoadFromFile(ghostDir_ / (trackDef_.id + ".ghost"));
    }
    ResetRace();
    return {};
}

void RaceWorld::ResetRace() noexcept {
    events_.clear();
    car_.Reset(carConfig_, track_, 2.0f, 2.6f); // Player starts on P6 grid slot
    car_.SetWetGripFactor(wetGripFactor_);
    prevCarState_ = car_.GetState();
    playerProgressS_ = 2.0;
    bumpCooldownSec_ = 0.0f;
    rivals_.Reset(carConfig_, track_, totalLaps_);
    ghost_.ResetRecording();
    session_.Reset(trackDef_.sectors, totalLaps_);
    session_.SetRacePosition(static_cast<int32_t>(AiRivalController::kNumRivals) + 1,
                             static_cast<int32_t>(AiRivalController::kNumRivals) + 1);
}

void RaceWorld::Step(float dt, const CarControlInput& input) {
    prevCarState_ = car_.GetState();
    const float prevS{prevCarState_.s};
    const float trackLen{std::max(1.0f, track_.GetTotalLength())};

    if (bumpCooldownSec_ > 0.0f) {
        bumpCooldownSec_ = std::max(0.0f, bumpCooldownSec_ - dt);
    }

    // 1. Evaluate Slipstream drafting behind any rival (ds in [2.5, 30 m], |dd| < 2.3 m, speed > 110 km/h)
    float maxSlipstream{0.0f};
    if (!session_.AreControlsLocked() && prevCarState_.speedKmh > 110.0f) {
        for (const auto& rival : rivals_.GetRivals()) {
            float ds{rival.car.GetState().s - prevCarState_.s};
            if (ds < -trackLen * 0.5f) {
                ds += trackLen;
            } else if (ds > trackLen * 0.5f) {
                ds -= trackLen;
            }
            const float dd{std::abs(rival.car.GetState().d - prevCarState_.d)};
            if (ds >= 2.5f && ds <= 30.0f && dd < 2.3f) {
                const float distFactor{1.0f - (ds - 2.5f) / 27.5f};
                const float latFactor{1.0f - dd / 2.3f};
                maxSlipstream = std::max(maxSlipstream, std::clamp(distFactor * (0.5f + 0.5f * latFactor), 0.0f, 1.0f));
            }
        }
    }
    car_.SetSlipstreamStrength(maxSlipstream);
    if (maxSlipstream > 0.25f && prevCarState_.slipstreamStrength <= 0.25f) {
        events_.push_back(SimEvent{.type = SimEventType::SlipstreamActive, .value0 = maxSlipstream});
    }

    // 2. Step Player Car
    const size_t evStart{events_.size()};
    car_.Step(dt, input, track_, session_.AreControlsLocked(), events_);

    // Update continuous player progress
    float deltaS{car_.GetState().s - prevS};
    if (deltaS < -trackLen * 0.5f) {
        deltaS += trackLen;
    } else if (deltaS > trackLen * 0.5f) {
        deltaS -= trackLen;
    }
    playerProgressS_ += static_cast<double>(deltaS);

    // 3. Step 5 AI Rivals
    rivals_.Step(dt, track_, session_.AreControlsLocked(), playerProgressS_, car_.GetState().d, totalLaps_,
                 wetGripFactor_);

    // 4. Car-to-Car Bump separation (|ds| < 4.3 m, |dd| < 2.05 m)
    if (!session_.AreControlsLocked()) {
        for (auto& rival : rivals_.GetRivalsMutable()) {
            const auto& rs{rival.car.GetState()};
            const auto& ps{car_.GetState()};
            float ds{rs.s - ps.s};
            if (ds < -trackLen * 0.5f) {
                ds += trackLen;
            } else if (ds > trackLen * 0.5f) {
                ds -= trackLen;
            }
            const float ddSigned{ps.d - rs.d};
            const float ddAbs{std::abs(ddSigned)};
            if (std::abs(ds) < 4.3f && ddAbs < 2.05f) {
                const float pushSign{(ddSigned >= 0.0f) ? 1.0f : -1.0f};
                const float overlap{(2.05f - ddAbs) * 0.55f};
                car_.ApplyExternalBump(pushSign * overlap, 0.03f, track_);
                rival.car.ApplyExternalBump(-pushSign * overlap, 0.03f, track_);
                if (bumpCooldownSec_ <= 0.0f) {
                    bumpCooldownSec_ = 0.28f;
                    events_.push_back(SimEvent{
                        .type = SimEventType::CarBump,
                        .value0 = std::abs(ps.speedKmh - rs.speedKmh),
                        .intVal = rival.id,
                    });
                }
            }
        }
    }

    // 5. Step RaceSession & compute live race position (1..6)
    const size_t sessionEvStart{events_.size()};
    session_.Step(dt, prevS, car_.GetState(), input, track_, car_, events_);
    int32_t pos{1};
    for (const auto& rival : rivals_.GetRivals()) {
        if (rival.totalProgressS > playerProgressS_) {
            ++pos;
        }
    }
    session_.SetRacePosition(pos, static_cast<int32_t>(AiRivalController::kNumRivals) + 1);

    // 6. Ghost Recording & Best-Lap Auto-Save
    if (session_.GetState().phase == RacePhase::Racing) {
        ghost_.RecordStep(dt, static_cast<float>(session_.GetState().currentLapTimeSec), car_.GetState());
    }
    for (size_t i{sessionEvStart}; i < events_.size(); ++i) {
        if (events_[i].type == SimEventType::LapComplete || events_[i].type == SimEventType::RaceFinish) {
            const double completedLapSec{static_cast<double>(events_[i].value0)};
            if (ghost_.CommitLapIfBest(completedLapSec) && !trackDef_.id.empty()) {
                (void)ghost_.SaveToFile(ghostDir_ / (trackDef_.id + ".ghost"));
            }
        }
    }
    (void)evStart;
}

} // namespace racer::sim
