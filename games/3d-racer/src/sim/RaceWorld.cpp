/**
 * @file RaceWorld.cpp
 * @brief Deterministic simulation world implementation with 5 AI rivals, slipstream, bump, and ghost recording.
 */
#include "sim/RaceWorld.hpp"
#include <algorithm>
#include <cmath>

namespace racer::sim {

namespace {

void ResolveCarPairCollision(ArcadeCar& carA, ArcadeCar& carB, const TrackSpline& track, float trackLen,
                             bool& outCollided, bool& outRearEnd, float& outRelSpeedKmh) noexcept {
    outCollided = false;
    outRearEnd = false;
    outRelSpeedKmh = 0.0f;
    const auto& a{carA.GetState()};
    const auto& b{carB.GetState()};
    float ds{b.s - a.s};
    if (ds < -trackLen * 0.5f) {
        ds += trackLen;
    } else if (ds > trackLen * 0.5f) {
        ds -= trackLen;
    }
    const float absDs{std::abs(ds)};
    const float ddSigned{a.d - b.d};
    const float absDd{std::abs(ddSigned)};
    outRelSpeedKmh = std::abs(a.speedKmh - b.speedKmh);

    // Rear-end bump: |ds| in [2.2, 4.35 m], |dd| < 1.55 m
    if (absDs >= 2.2f && absDs < 4.35f && absDd < 1.55f) {
        const bool bIsAhead{ds > 0.0f};
        ArcadeCar& rear{bIsAhead ? carA : carB};
        ArcadeCar& front{bIsAhead ? carB : carA};
        const float relMs{rear.GetState().speedMs - front.GetState().speedMs};
        if (relMs > 0.5f) {
            const float transfer{relMs * 0.42f};
            rear.ApplyRearEndImpulse(-transfer, glm::radians(2.1f));
            front.ApplyRearEndImpulse(transfer * 0.85f, glm::radians(-1.8f));
            outCollided = true;
            outRearEnd = true;
        }
        return;
    }

    // Side-by-side rub/bump: |dd| < 2.05 m, |ds| < 4.1 m
    if (absDs < 4.1f && absDd < 2.05f) {
        const float pushSign{(ddSigned >= 0.0f) ? 1.0f : -1.0f};
        const float overlap{(2.05f - absDd) * 0.55f};
        const float latImpulse{std::clamp(0.25f + overlap * 0.6f, 0.20f, 0.75f)};
        carA.ApplyExternalBump(pushSign * overlap, 0.025f, track);
        carB.ApplyExternalBump(-pushSign * overlap, 0.025f, track);
        carA.ApplyLateralImpulse(pushSign * latImpulse, -pushSign * 0.05f);
        carB.ApplyLateralImpulse(-pushSign * latImpulse, pushSign * 0.05f);
        outCollided = true;
    }
}

} // namespace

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
    eliminatorTimerSec_ = 20.0f;
    eliminatorActiveCount_ = static_cast<int32_t>(AiRivalController::kNumRivals) + 1;
    playerEliminated_ = false;
    rivalEliminated_.fill(false);
    rivals_.Reset(carConfig_, track_, totalLaps_);
    ghost_.ResetRecording();
    session_.SetTimeTrialMode(gameMode_ == GameMode::TimeTrial);
    session_.SetRollingStart(rollingStart_);
    session_.Reset(trackDef_.sectors, totalLaps_);
    const bool hasRivals{(gameMode_ != GameMode::TimeTrial && gameMode_ != GameMode::DriftAttack)};
    session_.SetRacePosition(hasRivals ? static_cast<int32_t>(AiRivalController::kNumRivals) + 1 : 1,
                             hasRivals ? static_cast<int32_t>(AiRivalController::kNumRivals) + 1 : 1);
}

void RaceWorld::Step(float dt, const CarControlInput& input) {
    prevCarState_ = car_.GetState();
    const float prevS{prevCarState_.s};
    const float trackLen{std::max(1.0f, track_.GetTotalLength())};

    if (bumpCooldownSec_ > 0.0f) {
        bumpCooldownSec_ = std::max(0.0f, bumpCooldownSec_ - dt);
    }

    // Dynamic 12-second smooth weather morphing
    if (dynamicWeather_ && std::abs(weatherWetness_ - targetWetness_) > 1e-4f) {
        const float rate{dt / 12.0f};
        if (weatherWetness_ < targetWetness_) {
            weatherWetness_ = std::min(targetWetness_, weatherWetness_ + rate);
        } else {
            weatherWetness_ = std::max(targetWetness_, weatherWetness_ - rate);
        }
        wetGripFactor_ = 1.0f - 0.14f * weatherWetness_;
        car_.SetWetGripFactor(wetGripFactor_);
    }

    const bool hasRivals{(gameMode_ != GameMode::TimeTrial && gameMode_ != GameMode::DriftAttack)};

    // 1. Evaluate Slipstream drafting behind any rival (ds in [2.5, 30 m], |dd| < 2.3 m, speed > 110 km/h)
    float maxSlipstream{0.0f};
    if (hasRivals && !session_.AreControlsLocked() && prevCarState_.speedKmh > 110.0f) {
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

    // 2. Step Player Car (apply cut penalty throttle/boost cap when active)
    CarControlInput effInput{input};
    if (session_.GetState().cutPenaltyTimerSec > 0.0f) {
        effInput.throttle *= 0.80f;
        effInput.boostPressed = false;
        effInput.boostHeld = false;
    }
    car_.Step(dt, effInput, track_, session_.AreControlsLocked(), events_);

    // Update continuous player progress
    float deltaS{car_.GetState().s - prevS};
    if (deltaS < -trackLen * 0.5f) {
        deltaS += trackLen;
    } else if (deltaS > trackLen * 0.5f) {
        deltaS -= trackLen;
    }
    playerProgressS_ += static_cast<double>(deltaS);

    // 3. Step 5 AI Rivals & resolve BOTH Player<->Rival AND Rival<->Rival collisions + Near-Miss bonus!
    if (hasRivals) {
        rivals_.Step(dt, track_, session_.AreControlsLocked(), playerProgressS_, car_.GetState().d, totalLaps_,
                     wetGripFactor_);

        if (!session_.AreControlsLocked() && !IsStartGhostActive()) {
            auto& rivalVec{rivals_.GetRivalsMutable()};
            for (size_t i{0}; i < rivalVec.size(); ++i) {
                bool hit{false};
                bool rearEnd{false};
                float relSpd{0.0f};
                ResolveCarPairCollision(car_, rivalVec[i].car, track_, trackLen, hit, rearEnd, relSpd);
                if (hit && bumpCooldownSec_ <= 0.0f) {
                    bumpCooldownSec_ = 0.28f;
                    events_.push_back(SimEvent{
                        .type = SimEventType::CarBump,
                        .value0 = relSpd,
                        .value1 = rearEnd ? 1.0f : 0.0f,
                        .intVal = rivalVec[i].id,
                    });
                } else if (!hit && rivalVec[i].nearMissCooldown <= 0.0f) {
                    // Near-Miss check: > 150 km/h, rel > 25 km/h, |ds| < 3.2 m, |dd| in (1.95, 2.95 m)
                    const auto& ps{car_.GetState()};
                    const auto& rs{rivalVec[i].car.GetState()};
                    float ds{rs.s - ps.s};
                    if (ds < -trackLen * 0.5f) ds += trackLen;
                    else if (ds > trackLen * 0.5f) ds -= trackLen;
                    const float absDd{std::abs(ps.d - rs.d)};
                    if (ps.speedKmh > 150.0f && relSpd > 25.0f && std::abs(ds) < 3.2f && absDd > 1.95f && absDd < 2.95f) {
                        rivalVec[i].nearMissCooldown = 1.5f;
                        car_.AddBonusPointsAndBoost(350, 12.0f);
                        events_.push_back(SimEvent{.type = SimEventType::NearMiss, .value0 = 350.0f, .intVal = 12});
                    }
                }
            }
            for (size_t i{0}; i < rivalVec.size(); ++i) {
                for (size_t j{i + 1u}; j < rivalVec.size(); ++j) {
                    bool rHit{false};
                    bool rRear{false};
                    float rRel{0.0f};
                    ResolveCarPairCollision(rivalVec[i].car, rivalVec[j].car, track_, trackLen, rHit, rRear, rRel);
                }
            }
        }
    }

    // 4. Step RaceSession & compute live race position (1..6)
    const size_t sessionEvStart{events_.size()};
    session_.Step(dt, prevS, car_.GetState(), input, track_, car_, events_);
    if (hasRivals) {
        int32_t pos{1};
        for (const auto& rival : rivals_.GetRivals()) {
            if (rival.totalProgressS > playerProgressS_) {
                ++pos;
            }
        }
        session_.SetRacePosition(pos, static_cast<int32_t>(AiRivalController::kNumRivals) + 1);
    } else {
        session_.SetRacePosition(1, 1);
    }

    // 4b. Eliminator countdown: every 20 s eliminate the lowest-progress active racer
    if (gameMode_ == GameMode::Eliminator && session_.GetState().phase == RacePhase::Racing && !playerEliminated_ &&
        eliminatorActiveCount_ > 1) {
        eliminatorTimerSec_ -= dt;
        if (eliminatorTimerSec_ <= 0.0f) {
            eliminatorTimerSec_ = 20.0f;
            int32_t worstIdx{-1}; // -1 = player, 0..4 = rival
            double worstS{playerProgressS_};
            for (size_t i{0}; i < rivals_.GetRivals().size(); ++i) {
                if (!rivalEliminated_[i] && rivals_.GetRivals()[i].totalProgressS < worstS) {
                    worstS = rivals_.GetRivals()[i].totalProgressS;
                    worstIdx = static_cast<int32_t>(i);
                }
            }
            if (worstIdx < 0) {
                playerEliminated_ = true;
            } else {
                rivalEliminated_[static_cast<size_t>(worstIdx)] = true;
            }
            eliminatorActiveCount_ = std::max(1, eliminatorActiveCount_ - 1);
        }
    }

    // 5. Ghost Recording & Best-Lap Auto-Save (skip when TimeTrial lap is invalidated by track cut)
    if (session_.GetState().phase == RacePhase::Racing) {
        ghost_.RecordStepWithS(dt, static_cast<float>(session_.GetState().currentLapTimeSec), car_.GetState().s,
                               car_.GetState());
    }
    for (size_t i{sessionEvStart}; i < events_.size(); ++i) {
        if (events_[i].type == SimEventType::LapComplete || events_[i].type == SimEventType::RaceFinish) {
            if (session_.GetState().currentLapInvalidated) {
                ghost_.ResetRecording();
            } else {
                const double completedLapSec{static_cast<double>(events_[i].value0)};
                if (ghost_.CommitLapIfBest(completedLapSec) && !trackDef_.id.empty()) {
                    (void)ghost_.SaveToFile(ghostDir_ / (trackDef_.id + ".ghost"));
                }
            }
        }
    }
}

std::vector<RacerStandingEntry> RaceWorld::GetStandings() const {
    const bool hasRivals{(gameMode_ != GameMode::TimeTrial && gameMode_ != GameMode::DriftAttack)};
    std::vector<RacerStandingEntry> list{};
    list.reserve(hasRivals ? (AiRivalController::kNumRivals + 1u) : 1u);
    list.push_back(RacerStandingEntry{
        .position = 1,
        .name = "YOU",
        .carClass = carConfig_.name,
        .totalProgressS = playerProgressS_,
        .gapSec = 0.0f,
        .gpPoints = gpStandingsPts_[0],
        .isPlayer = true,
    });
    if (hasRivals) {
        for (const auto& rv : rivals_.GetRivals()) {
            const size_t slot{static_cast<size_t>(std::clamp(rv.id + 1, 1, 5))};
            list.push_back(RacerStandingEntry{
                .position = 1,
                .name = rv.profile.name,
                .carClass = rv.profile.model,
                .totalProgressS = rv.totalProgressS,
                .gapSec = 0.0f,
                .gpPoints = gpStandingsPts_[slot],
                .isPlayer = false,
            });
        }
    }
    std::sort(list.begin(), list.end(),
              [](const RacerStandingEntry& a, const RacerStandingEntry& b) {
                  return a.totalProgressS > b.totalProgressS;
              });
    const double leaderS{list.empty() ? 0.0 : list.front().totalProgressS};
    const float refSpeedMs{std::max(18.0f, car_.GetState().speedMs)};
    for (size_t i{0}; i < list.size(); ++i) {
        list[i].position = static_cast<int32_t>(i + 1u);
        list[i].gapSec = static_cast<float>((leaderS - list[i].totalProgressS) / refSpeedMs);
    }
    return list;
}

} // namespace racer::sim
