/**
 * @file RaceSession.cpp
 * @brief Time-Trial countdown, sub-tick sector/finish gate interpolation, and Wrong-Way detection.
 */
#include "sim/RaceSession.hpp"
#include <algorithm>
#include <cmath>

namespace racer::sim {

void RaceSession::Reset(const std::array<float, 2>& sectorFractions, int32_t totalLaps) noexcept {
    sectorFractions_ = sectorFractions;
    state_ = RaceSessionState{};
    state_.phase = RacePhase::Countdown;
    state_.countdownTimer = 2.7f;
    state_.lastCountdownTick = 4;
    state_.currentLap = 1;
    state_.totalLaps = std::max(1, totalLaps);
}

void RaceSession::Step(float dt, float prevS, const ArcadeCarState& carState, const CarControlInput& input,
                       const TrackSpline& track, ArcadeCar& car, std::vector<SimEvent>& outEvents) {
    if (!track.IsBuilt() || !std::isfinite(dt) || dt <= 0.0f) {
        return;
    }

    if (state_.splitBannerTimerSec > 0.0f) {
        state_.splitBannerTimerSec = std::max(0.0f, state_.splitBannerTimerSec - dt);
    }

    if (state_.phase == RacePhase::Countdown) {
        state_.countdownTimer -= dt;
        const int32_t tick{static_cast<int32_t>(std::ceil(state_.countdownTimer / 0.9f))};
        if (tick < state_.lastCountdownTick && tick >= 1 && tick <= 3) {
            state_.lastCountdownTick = tick;
            outEvents.push_back(SimEvent{.type = SimEventType::CountdownTick, .intVal = tick});
        }

        // Start-Boost window [-0.25 s .. +0.08 s] around GO!
        if (!state_.startBoostEvaluated && state_.countdownTimer <= 0.25f && input.throttle > 0.5f) {
            state_.startBoostEvaluated = true;
            state_.startBoostAwarded = true;
        }

        if (state_.countdownTimer <= 0.0f) {
            state_.phase = RacePhase::Racing;
            outEvents.push_back(SimEvent{.type = SimEventType::CountdownGo});
            if (rollingStart_) {
                car.ApplyStartBoostImpulse(36.0f);
            }
            if (state_.startBoostAwarded) {
                car.ApplyStartBoostImpulse(car.GetConfig().boost.startBoostImpulseKmh);
                outEvents.push_back(
                    SimEvent{.type = SimEventType::StartBoost, .value0 = car.GetConfig().boost.startBoostImpulseKmh});
            }
        }
        return;
    }

    if (state_.phase == RacePhase::Finished) {
        return;
    }

    // Late Start-Boost grace window (+0.08 s after GO!)
    if (!state_.startBoostEvaluated && state_.totalRaceTimeSec <= 0.08 && input.throttle > 0.5f) {
        state_.startBoostEvaluated = true;
        state_.startBoostAwarded = true;
        car.ApplyStartBoostImpulse(car.GetConfig().boost.startBoostImpulseKmh);
        outEvents.push_back(
            SimEvent{.type = SimEventType::StartBoost, .value0 = car.GetConfig().boost.startBoostImpulseKmh});
    }

    const double dDt{static_cast<double>(dt)};
    const float L{track.GetTotalLength()};
    const float delta{track.SignedDeltaS(prevS, carState.s)};

    const TrackSample curSample{track.EvaluateAtS(carState.s)};
    if (state_.cutPenaltyTimerSec > 0.0f) {
        state_.cutPenaltyTimerSec = std::max(0.0f, state_.cutPenaltyTimerSec - dt);
    }

    // Track-limits & corner-cut detection (Beta-02)
    const float halfRoad{curSample.width * 0.5f};
    const bool offTrack{!carState.isAirborne && std::abs(carState.d) > (halfRoad + 1.35f) && carState.speedKmh > 60.0f};
    const bool cuttingInside{offTrack && (carState.d * curSample.curvature > 0.0f)};
    if (cuttingInside || (offTrack && std::abs(carState.d) > halfRoad + 1.4f)) {
        state_.offTrackAccumSec += dt;
        state_.cutWarningActive = true;
        if (state_.offTrackAccumSec > 0.65f) {
            if (isTimeTrial_) {
                state_.currentLapInvalidated = true;
            } else {
                state_.cutPenaltyTimerSec = 2.0f;
            }
        }
    } else {
        state_.offTrackAccumSec = std::max(0.0f, state_.offTrackAccumSec - dt * 1.5f);
        state_.cutWarningActive = false;
    }

    // Wrong-Way detection: dot(ForwardXZ(psi), tangent) < -0.35 for > 0.60 s
    const glm::vec3 fwd{ArcadeCar::ForwardXZ(carState.yawRad)};
    const glm::vec2 fwdXZ{fwd.x, fwd.z};
    const glm::vec2 tanXZ{curSample.tangent.x, curSample.tangent.z};
    const float tanLen{glm::length(tanXZ)};
    const float align{(tanLen > 1e-4f) ? glm::dot(fwdXZ, tanXZ / tanLen) : 1.0f};
    if (align < -0.35f) {
        state_.wrongWayTimerSec += dt;
        if (!state_.wrongWay && state_.wrongWayTimerSec > 0.60f) {
            state_.wrongWay = true;
            outEvents.push_back(SimEvent{.type = SimEventType::WrongWayChanged, .intVal = 1});
        }
    } else {
        state_.wrongWayTimerSec = 0.0f;
        if (state_.wrongWay) {
            state_.wrongWay = false;
            outEvents.push_back(SimEvent{.type = SimEventType::WrongWayChanged, .intVal = 0});
        }
    }

    // Sub-tick gate crossing check (forward motion only)
    bool crossedFinish{false};
    double finishCarrySec{0.0};

    if (delta > 1e-5f && !carState.isReversing) {
        const float gateS1{sectorFractions_[0] * L};
        const float gateS2{sectorFractions_[1] * L};

        auto checkGate = [&](float gateS, double& outFrac) -> bool {
            const float distToGate{track.WrapS(gateS - prevS)};
            if (distToGate > 0.0f && distToGate <= delta) {
                outFrac = std::clamp(static_cast<double>(distToGate) / static_cast<double>(delta), 0.0, 1.0);
                return true;
            }
            return false;
        };

        double frac{0.0};
        if ((state_.sectorMask & 0b01u) == 0u && checkGate(gateS1, frac)) {
            state_.sectorMask |= 0b01u;
            const double splitTime{state_.currentLapTimeSec + dDt * frac};
            if (state_.bestSectorTimesSec[0] > 0.0) {
                state_.lastSplitDeltaSec = splitTime - state_.bestSectorTimesSec[0];
                state_.bestSectorTimesSec[0] = std::min(state_.bestSectorTimesSec[0], splitTime);
            } else {
                state_.bestSectorTimesSec[0] = splitTime;
                state_.lastSplitDeltaSec = 0.0;
            }
            state_.splitBannerTimerSec = 2.5f;
            outEvents.push_back(SimEvent{.type = SimEventType::CheckpointSplit,
                                         .value0 = static_cast<float>(splitTime),
                                         .value1 = static_cast<float>(state_.lastSplitDeltaSec),
                                         .intVal = 1});
        }

        if ((state_.sectorMask & 0b01u) != 0u && (state_.sectorMask & 0b10u) == 0u && checkGate(gateS2, frac)) {
            state_.sectorMask |= 0b10u;
            const double splitTime{state_.currentLapTimeSec + dDt * frac};
            if (state_.bestSectorTimesSec[1] > 0.0) {
                state_.lastSplitDeltaSec = splitTime - state_.bestSectorTimesSec[1];
                state_.bestSectorTimesSec[1] = std::min(state_.bestSectorTimesSec[1], splitTime);
            } else {
                state_.bestSectorTimesSec[1] = splitTime;
                state_.lastSplitDeltaSec = 0.0;
            }
            state_.splitBannerTimerSec = 2.5f;
            outEvents.push_back(SimEvent{.type = SimEventType::CheckpointSplit,
                                         .value0 = static_cast<float>(splitTime),
                                         .value1 = static_cast<float>(state_.lastSplitDeltaSec),
                                         .intVal = 2});
        }

        if (state_.sectorMask == 0b11u && checkGate(0.0f, frac)) {
            crossedFinish = true;
            const double lapTime{state_.currentLapTimeSec + dDt * frac};
            finishCarrySec = dDt * (1.0 - frac);

            const int32_t completedLapIdx{state_.currentLap - 1};
            if (completedLapIdx >= 0 && completedLapIdx < 3) {
                state_.lapTimesSec[static_cast<size_t>(completedLapIdx)] = lapTime;
            }
            if (state_.bestSectorTimesSec[2] > 0.0) {
                state_.lastSplitDeltaSec = lapTime - state_.bestSectorTimesSec[2];
                state_.bestSectorTimesSec[2] = std::min(state_.bestSectorTimesSec[2], lapTime);
            } else {
                state_.bestSectorTimesSec[2] = lapTime;
                state_.lastSplitDeltaSec = 0.0;
            }
            state_.splitBannerTimerSec = 2.5f;
            state_.totalRaceTimeSec += dDt * frac;

            outEvents.push_back(SimEvent{.type = SimEventType::LapComplete,
                                         .value0 = static_cast<float>(lapTime),
                                         .value1 = static_cast<float>(state_.lastSplitDeltaSec),
                                         .intVal = state_.currentLap});

            if (state_.currentLap >= state_.totalLaps) {
                state_.phase = RacePhase::Finished;
                state_.currentLapTimeSec = lapTime;
                outEvents.push_back(SimEvent{.type = SimEventType::RaceFinish,
                                             .value0 = static_cast<float>(state_.totalRaceTimeSec),
                                             .intVal = carState.totalDriftPts});
                return;
            }

            ++state_.currentLap;
            state_.sectorMask = 0u;
            state_.currentLapInvalidated = false;
            state_.offTrackAccumSec = 0.0f;
            state_.cutWarningActive = false;
            state_.currentLapTimeSec = finishCarrySec;
            state_.totalRaceTimeSec += finishCarrySec;
        }
    }

    if (!crossedFinish) {
        state_.totalRaceTimeSec += dDt;
        state_.currentLapTimeSec += dDt;
    }
}

} // namespace racer::sim
