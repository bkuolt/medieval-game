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
        {"Valkyrie", "assets/models/car/phantom_r.glb", {1.00f, 0.28f, 0.30f}, 0.96f, -2.6f, 0.8f},
        {"Solaris", "assets/models/car/apex_s.glb", {1.00f, 0.80f, 0.16f}, 0.94f, 2.6f, 0.6f},
        {"Cobalt", "assets/models/car/coupe.glb", {0.18f, 0.68f, 1.00f}, 0.91f, -2.4f, 0.5f},
        {"Emerald", "assets/models/car/apex_s.glb", {0.22f, 0.88f, 0.45f}, 0.89f, 2.4f, 0.4f},
        {"Violet", "assets/models/car/coupe.glb", {0.76f, 0.34f, 0.96f}, 0.87f, -2.0f, 0.3f},
    }};

    for (size_t i{0}; i < kNumRivals; ++i) {
        auto& r{rivals_[i]};
        r.id = static_cast<int32_t>(i);
        r.profile = kProfiles[i];
        r.lap = 1;
        r.sectorMask = 0u;
        r.nearMissCooldown = 0.0f;
        // Grid positions: P1 at s = 28 m down to P5 at s = 8 m (Player is P6 at s = 2.0 m)
        const float gridS{28.0f - static_cast<float>(i) * 5.0f};
        const float gridD{(i % 2 == 0) ? -2.8f : 2.8f};
        CarConfig rivalCfg{baseConfig};
        rivalCfg.physics.topSpeedNormalKmh *= r.profile.baseSkill;
        rivalCfg.physics.topSpeedBoostKmh *= r.profile.baseSkill;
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
            const TrackSample nearSample{track.EvaluateAtS(track.WrapS(r.prevState.s + 12.0f))};
            const TrackSample farSample{track.EvaluateAtS(track.WrapS(r.prevState.s + 28.0f))};

            // Dynamic lane selection + simple overtaking avoidance
            r.laneChangeTimer -= dt;
            if (r.laneChangeTimer <= 0.0f) {
                r.laneChangeTimer = 2.4f + static_cast<float>(i) * 0.45f;
                // Hug apex on curved sections
                const float apexShift{-std::clamp(farSample.curvature * 240.0f, -3.2f, 3.2f)};
                r.targetLaneD = std::clamp(apexShift + r.profile.preferredLaneD * 0.35f, -3.8f, 3.8f);
            }
            // Avoid player or other AI rivals close ahead/beside
            const float dsToPlayer{static_cast<float>(playerProgressS - r.totalProgressS)};
            if (dsToPlayer > -3.0f && dsToPlayer < 14.0f && std::abs(r.prevState.d - playerD) < 2.6f) {
                r.targetLaneD = (playerD >= 0.0f) ? -3.2f : 3.2f;
            }
            for (size_t j{0}; j < kNumRivals; ++j) {
                if (j == i) continue;
                const float dsOther{track.SignedDeltaS(r.prevState.s, rivals_[j].prevState.s)};
                if (dsOther > 0.5f && dsOther < 12.0f && std::abs(r.prevState.d - rivals_[j].prevState.d) < 2.2f) {
                    r.targetLaneD = (rivals_[j].prevState.d >= 0.0f) ? -3.0f : 3.0f;
                    break;
                }
            }

            const glm::vec3 targetPos{nearSample.pos + nearSample.right * r.targetLaneD};
            const glm::vec3 toTarget{targetPos - r.prevState.worldPos};
            const float desiredYaw{YawFromDirXZ(toTarget)};
            const float yawErr{ArcadeCar::WrapAnglePi(desiredYaw - r.prevState.yawRad)};

            input.steer = std::clamp(yawErr * 1.95f, -1.0f, 1.0f);
            input.throttle = 1.0f;

            // Auto-drift on sharper corners
            const float curvAbs{std::max(std::abs(nearSample.curvature), std::abs(farSample.curvature))};
            if (curvAbs > 0.0085f && r.prevState.speedKmh > 125.0f && std::abs(input.steer) > 0.42f) {
                input.driftHeld = true;
            }

            // Fair rubberbanding (disabled in final 300 m of last lap!)
            const bool inFinalStretch{(totalRaceDist - playerProgressS) < 300.0 ||
                                      (totalRaceDist - r.totalProgressS) < 300.0};
            if (!inFinalStretch) {
                const double gapM{r.totalProgressS - playerProgressS};
                if (gapM > 85.0) {
                    input.throttle = 0.84f;
                } else if (gapM < -75.0) {
                    if (r.prevState.boostPercent >= 35.0f) {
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
