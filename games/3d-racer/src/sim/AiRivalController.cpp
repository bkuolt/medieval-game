/**
 * @file AiRivalController.cpp
 * @brief 5 AI rivals: grid s = 8..28 m, 12m/28m look-ahead steering, auto-drift, lane avoidance, and fair rubberbanding.
 */
#include "sim/AiRivalController.hpp"
#include <algorithm>
#include <cmath>

namespace racer::sim {

namespace {

[[nodiscard]] float YawFromDirXZ(const glm::vec3& dir) noexcept {
    return std::atan2(dir.x, -dir.z);
}

} // namespace

void AiRivalController::Reset(const CarConfig& baseConfig, const TrackSpline& track, int32_t totalLaps) noexcept {
    (void)totalLaps;
    scratchEvents_.reserve(16);

    static const std::array<AiRivalProfile, kNumRivals> kProfiles{{
        {"Valkyrie", "assets/models/car/phantom_r.glb", {0.65f, 0.05f, 0.05f}, 0.96f, -2.6f, 0.8f},
        {"Solaris", "assets/models/car/apex_s.glb", {0.84f, 0.60f, 0.06f}, 0.94f, 2.6f, 0.6f},
        {"Cobalt", "assets/models/car/coupe.glb", {0.62f, 0.65f, 0.69f}, 0.91f, -2.4f, 0.5f},
        {"Emerald", "assets/models/car/apex_s.glb", {0.05f, 0.22f, 0.10f}, 0.89f, 2.4f, 0.4f},
        {"Violet", "assets/models/car/coupe.glb", {0.06f, 0.15f, 0.40f}, 0.87f, -2.0f, 0.3f},
    }};

    for (size_t i{0}; i < kNumRivals; ++i) {
        auto& r{rivals_[i]};
        r.id = static_cast<int32_t>(i);
        r.profile = kProfiles[i];
        r.lap = 1;
        r.sectorMask = 0u;
        r.nearMissCooldown = 0.0f;
        r.hardImpactCount = 0;
        // Grid positions: P1 at s = 28 m down to P5 at s = 8 m (Player is P6 at s = 2.0 m)
        const float gridS{28.0f - static_cast<float>(i) * 5.0f};
        const float gridD{(i % 2 == 0) ? -2.8f : 2.8f};
        const float diffScale{DifficultySpeedScale(difficulty_)};
        CarConfig rivalCfg{baseConfig};
        rivalCfg.physics.topSpeedNormalKmh *= r.profile.baseSkill * diffScale;
        rivalCfg.physics.topSpeedBoostKmh *= r.profile.baseSkill * diffScale;
        r.car.Reset(rivalCfg, track, gridS, gridD);
        r.prevState = r.car.GetState();
        r.totalProgressS = static_cast<double>(gridS);
        r.targetLaneD = r.profile.preferredLaneD;
        r.laneChangeTimer = 1.5f + static_cast<float>(i) * 0.7f;
    }
}

void AiRivalController::Step(float dt, const TrackSpline& track, bool controlsLocked, double playerProgressS,
                             float playerD, int32_t totalLaps, float wetGripFactor) noexcept {
    if (!track.IsBuilt()) {
        return;
    }
    const float trackLen{std::max(1.0f, track.GetTotalLength())};
    const double totalRaceDist{static_cast<double>(totalLaps) * static_cast<double>(trackLen)};

    for (size_t i{0}; i < kNumRivals; ++i) {
        auto& r{rivals_[i]};
        r.prevState = r.car.GetState();
        const float prevS{r.prevState.s};
        r.car.SetWetGripFactor(wetGripFactor);

        CarControlInput input{};
        if (!controlsLocked) {
            const float curvAheadPeak{std::max(std::abs(track.EvaluateAtS(track.WrapS(r.prevState.s + 12.0f)).curvature),
                                               std::abs(track.EvaluateAtS(track.WrapS(r.prevState.s + 26.0f)).curvature))};
            const float lookScale{(curvAheadPeak > 0.015f) ? 0.38f : 0.55f};
            const float lookNearM{std::clamp(r.prevState.speedMs * lookScale, 9.0f, 34.0f)};
            const float lookFarM{std::max(lookNearM + 18.0f, 32.0f)};
            const TrackSample nearSample{track.EvaluateAtS(track.WrapS(r.prevState.s + lookNearM))};
            const TrackSample farSample{track.EvaluateAtS(track.WrapS(r.prevState.s + lookFarM))};

            // Dynamic lane selection + simple overtaking avoidance
            r.laneChangeTimer -= dt;
            if (r.laneChangeTimer <= 0.0f) {
                r.laneChangeTimer = 2.4f + static_cast<float>(i) * 0.45f;
                // Hug apex on curved sections
                const float apexShift{-std::clamp(farSample.curvature * 190.0f, -2.6f, 2.6f)};
                r.targetLaneD = std::clamp(apexShift + r.profile.preferredLaneD * 0.25f, -3.2f, 3.2f);
            }
            // Avoid player close ahead/beside; defend inside line when player closes rapidly behind on a straight
            const float dsToPlayer{static_cast<float>(playerProgressS - r.totalProgressS)};
            if (dsToPlayer > -3.0f && dsToPlayer < 14.0f && std::abs(r.prevState.d - playerD) < 2.6f) {
                r.targetLaneD = (playerD >= 0.0f) ? -2.8f : 2.8f;
            } else if (dsToPlayer <= -2.5f && dsToPlayer > -18.0f && curvAheadPeak < 0.006f &&
                       difficulty_ != AiDifficulty::Easy) {
                const float blockD{std::clamp(playerD, -3.0f, 3.0f)};
                r.targetLaneD = glm::mix(r.targetLaneD, blockD, 0.35f * dt);
            }
            for (size_t j{0}; j < kNumRivals; ++j) {
                if (j == i) continue;
                const float dsOther{track.SignedDeltaS(r.prevState.s, rivals_[j].prevState.s)};
                if (dsOther > 0.5f && dsOther < 12.0f && std::abs(r.prevState.d - rivals_[j].prevState.d) < 2.2f) {
                    r.targetLaneD = (rivals_[j].prevState.d >= 0.0f) ? -2.6f : 2.6f;
                    break;
                }
            }

            // Clamp target lane comfortably inside track walls (pull back to center near walls or tight hairpins)
            const float maxSafeLane{std::max(1.0f, nearSample.width * 0.5f - 2.9f)};
            const bool nearWall{std::abs(r.prevState.d) > (nearSample.width * 0.5f - 2.9f)};
            const float hairpinCenterFactor{(curvAheadPeak > 0.014f || nearWall) ? 0.25f : 1.0f};
            const float targetD{std::clamp(r.targetLaneD * hairpinCenterFactor, -maxSafeLane, maxSafeLane)};
            const glm::vec3 targetPos{nearSample.pos + nearSample.right * targetD};
            const glm::vec3 toTarget{targetPos - r.prevState.worldPos};
            const float desiredYaw{YawFromDirXZ(toTarget)};
            const float yawErr{ArcadeCar::WrapAnglePi(desiredYaw - r.prevState.yawRad)};

            const float steerGain{(curvAheadPeak > 0.014f || nearWall)
                                      ? 1.95f
                                      : glm::mix(1.95f, 1.35f, std::clamp(r.prevState.speedKmh / 200.0f, 0.0f, 1.0f))};
            input.steer = std::clamp(yawErr * steerGain, -1.0f, 1.0f);
            input.throttle = 1.0f;

            // Look-ahead corner braking for realistic tire physics (scaled by AI difficulty)
            bool needCornerBrake{false};
            const float muDiffScale{(difficulty_ == AiDifficulty::Easy)
                                        ? 0.50f
                                        : ((difficulty_ == AiDifficulty::Ace)
                                               ? 0.63f
                                               : ((difficulty_ == AiDifficulty::Pro) ? 0.60f : 0.58f))};
            const float muEff{std::max(0.35f, r.car.GetConfig().physics.tireGripMu * wetGripFactor * muDiffScale)};
            const float maxDecel{0.62f * muEff * 9.81f};
            for (float dist : {0.0f, 12.0f, 24.0f, 38.0f, 56.0f, 78.0f, 100.0f}) {
                const float curvAtDist{std::abs(track.EvaluateAtS(track.WrapS(r.prevState.s + dist)).curvature)};
                const float vMax{std::sqrt(muEff * 9.81f / std::max(curvAtDist, 1e-4f))};
                const float vReq{std::sqrt(vMax * vMax + 2.0f * maxDecel * dist)};
                if (r.prevState.speedMs > vReq) {
                    needCornerBrake = true;
                    input.throttle = 0.0f;
                    input.brake = std::max(input.brake, std::clamp((r.prevState.speedMs - vReq) / 4.5f, 0.25f, 1.0f));
                }
            }

            // Controlled auto-drift only on moderate corners in Phase 5.2 (grip driving keeps hairpins clean)
            (void)farSample;

            // Fair rubberbanding (disabled in final 300 m of last lap!)
            const bool inFinalStretch{(totalRaceDist - playerProgressS) < 300.0 ||
                                      (totalRaceDist - r.totalProgressS) < 300.0};
            if (!inFinalStretch) {
                const double gapM{r.totalProgressS - playerProgressS};
                if (gapM > 85.0) {
                    if (!needCornerBrake) {
                        input.throttle = 0.84f;
                    }
                } else if (gapM < -75.0) {
                    if (!needCornerBrake && r.prevState.boostPercent >= 35.0f) {
                        input.boostPressed = true;
                        input.boostHeld = true;
                    }
                    r.car.SetSlipstreamStrength(0.65f);
                } else {
                    r.car.SetSlipstreamStrength(0.0f);
                }
            } else {
                r.car.SetSlipstreamStrength(0.0f);
            }
        }

        scratchEvents_.clear();
        r.car.Step(dt, input, track, controlsLocked, scratchEvents_);
        for (const auto& ev : scratchEvents_) {
            if (ev.type == SimEventType::WallHardImpact) {
                ++r.hardImpactCount;
            }
        }

        // Track continuous total progress with sectorMask anti-false-lap protection
        const float curS{r.car.GetState().s};
        if (curS > trackLen * 0.30f && curS < trackLen * 0.45f) {
            r.sectorMask |= 0b01u;
        }
        if ((r.sectorMask & 0b01u) != 0u && curS > trackLen * 0.62f && curS < trackLen * 0.80f) {
            r.sectorMask |= 0b10u;
        }
        float deltaS{curS - prevS};
        if (deltaS < -trackLen * 0.5f) {
            deltaS += trackLen;
            if ((r.sectorMask & 0b11u) == 0b11u) {
                ++r.lap;
                r.sectorMask = 0u;
            }
        } else if (deltaS > trackLen * 0.5f) {
            deltaS -= trackLen;
        }
        r.totalProgressS += static_cast<double>(deltaS);
        if (r.nearMissCooldown > 0.0f) {
            r.nearMissCooldown = std::max(0.0f, r.nearMissCooldown - dt);
        }
    }
}

} // namespace racer::sim
