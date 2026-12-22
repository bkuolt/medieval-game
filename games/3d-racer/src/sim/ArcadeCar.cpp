/**
 * @file ArcadeCar.cpp
 * @brief 120 Hz arcade drift vehicle physics implementation.
 */
#include "sim/ArcadeCar.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace racer::sim {

namespace {

constexpr float kKmhToMs{1.0f / 3.6f};
constexpr float kMsToKmh{3.6f};

[[nodiscard]] float YawFromDirXZ(const glm::vec3& dir) noexcept {
    return std::atan2(dir.x, -dir.z);
}

[[nodiscard]] float Approach(float current, float target, float maxDelta) noexcept {
    if (current < target) {
        return std::min(current + maxDelta, target);
    }
    return std::max(current - maxDelta, target);
}

[[nodiscard]] float LerpAngle(float a, float b, float t) noexcept {
    return ArcadeCar::WrapAnglePi(a + ArcadeCar::WrapAnglePi(b - a) * std::clamp(t, 0.0f, 1.0f));
}

} // namespace

glm::vec3 ArcadeCar::ForwardXZ(float yawRad) noexcept {
    return glm::vec3{std::sin(yawRad), 0.0f, -std::cos(yawRad)};
}

glm::vec3 ArcadeCar::RightXZ(float yawRad) noexcept {
    return glm::vec3{std::cos(yawRad), 0.0f, std::sin(yawRad)};
}

float ArcadeCar::WrapAnglePi(float rad) noexcept {
    if (!std::isfinite(rad)) {
        return 0.0f;
    }
    constexpr float kTwoPi{glm::two_pi<float>()};
    constexpr float kPi{glm::pi<float>()};
    float r{std::fmod(rad + kPi, kTwoPi)};
    if (r < 0.0f) {
        r += kTwoPi;
    }
    return r - kPi;
}

float ArcadeCar::SpringDamper1D::Step(float target, float stiffness, float damping, float dt) noexcept {
    const float force{(target - value) * stiffness - velocity * damping};
    velocity += force * dt;
    value += velocity * dt;
    if (!std::isfinite(value) || !std::isfinite(velocity)) {
        Reset();
    }
    return value;
}

void ArcadeCar::Reset(const CarConfig& config, const TrackSpline& track, float startS) noexcept {
    config_ = config;
    state_ = ArcadeCarState{};
    prevThrottle_ = 0.0f;
    wallImpactCooldown_ = 0.0f;
    closeWallBonusCooldown_ = 0.0f;
    curbBonusCooldown_ = 0.0f;
    stuckTimer_ = 0.0f;
    respawnHoldTimer_ = 0.0f;
    lastDriftDir_ = 0;
    pitchSpring_.Reset();
    rollSpring_.Reset();
    heaveSpring_.Reset();

    const float ws{track.WrapS(startS)};
    const TrackSample sample{track.EvaluateAtS(ws)};
    state_.s = ws;
    state_.d = 0.0f;
    state_.worldPos = sample.pos;
    state_.trackGroundY = sample.pos.y;
    state_.carY = sample.pos.y;
    state_.verticalVel = 0.0f;
    state_.yawRad = YawFromDirXZ(sample.tangent);
    state_.velAngleRad = state_.yawRad;
    state_.gear = 1;
    state_.comboMult = 1;
    UpdateChassisTransform(sample, 1.0f / 120.0f, 0.0f, 0.0f);
}

void ArcadeCar::ApplyStartBoostImpulse(float impulseKmh) noexcept {
    if (!std::isfinite(impulseKmh) || impulseKmh <= 0.0f) {
        return;
    }
    state_.speedMs += impulseKmh * kKmhToMs;
    state_.speedKmh = state_.speedMs * kMsToKmh;
    state_.exitBoostTier = ExitBoostTier::Super;
    state_.exitBoostTimer = 0.7f;
    state_.exitBoostBonusKmh = impulseKmh;
}

void ArcadeCar::ResetToCenterline(const TrackSpline& track, float resetSpeedKmh) noexcept {
    const TrackSample sample{track.EvaluateAtS(state_.s)};
    state_.d = 0.0f;
    state_.worldPos = sample.pos;
    state_.trackGroundY = sample.pos.y;
    state_.carY = sample.pos.y;
    state_.verticalVel = 0.0f;
    state_.yawRad = YawFromDirXZ(sample.tangent);
    state_.velAngleRad = state_.yawRad;
    state_.slipAngleDeg = 0.0f;
    state_.speedMs = resetSpeedKmh * kKmhToMs;
    state_.speedKmh = resetSpeedKmh;
    state_.driftState = DriftState::NormalGrip;
    state_.driftDir = 0;
    state_.driftTimer = 0.0f;
    state_.pendingDriftPts = 0.0f;
    state_.comboMult = 1;
    state_.inWallSlide = false;
    stuckTimer_ = 0.0f;
    respawnHoldTimer_ = 0.0f;
    UpdateChassisTransform(sample, 1.0f / 120.0f, 0.0f, 0.0f);
}

void ArcadeCar::UpdateChassisTransform(const TrackSample& sample, float dt, float steerInput, float accelMs2) noexcept {
    const float targetPitch{std::clamp(-accelMs2 * 0.0014f, glm::radians(-1.8f), glm::radians(2.2f))};
    const float lateralFactor{
        std::clamp(steerInput * (state_.speedKmh / 200.0f) + glm::radians(state_.slipAngleDeg) * 0.65f, -1.0f, 1.0f)};
    const float targetRoll{std::clamp(lateralFactor * glm::radians(3.2f), glm::radians(-3.2f), glm::radians(3.2f))};
    const float curbHeave{state_.onCurb ? (0.025f * std::sin(state_.s * 4.5f)) : 0.0f};

    state_.chassisPitchRad = pitchSpring_.Step(targetPitch, 85.0f, 14.0f, dt);
    state_.chassisRollRad = rollSpring_.Step(targetRoll, 90.0f, 15.0f, dt);
    const float heaveOffset{heaveSpring_.Step(curbHeave, 180.0f, 18.0f, dt)};

    state_.worldPos.y = state_.carY + heaveOffset;

    // Align car's local up to banked track up, rotated around yaw
    const glm::vec3 trackUp{sample.up};
    const glm::vec3 fwdFlat{ForwardXZ(state_.yawRad)};
    const glm::vec3 rightProj{glm::normalize(glm::cross(fwdFlat, trackUp))};
    const glm::vec3 fwdProj{glm::normalize(glm::cross(trackUp, rightProj))};
    // glTF -Z forward => basis column 2 is -fwdProj
    glm::mat3 basis{rightProj, trackUp, -fwdProj};
    const glm::quat baseQuat{glm::quat_cast(basis)};
    const glm::quat pitchQuat{glm::angleAxis(state_.chassisPitchRad, glm::vec3{1.0f, 0.0f, 0.0f})};
    const glm::quat rollQuat{glm::angleAxis(state_.chassisRollRad, glm::vec3{0.0f, 0.0f, 1.0f})};
    state_.chassisRot = glm::normalize(baseQuat * pitchQuat * rollQuat);

    // Wheel spin & visual front steering angle
    const float wheelRadius{std::max(config_.physics.wheelRadiusM, 0.1f)};
    const float dSpin{(state_.speedMs / wheelRadius) * dt};
    const float rearMult{(state_.driftState == DriftState::ActiveDrift) ? 1.35f : 1.0f};
    state_.wheelSpinRad[0] += dSpin;
    state_.wheelSpinRad[1] += dSpin;
    state_.wheelSpinRad[2] += dSpin * rearMult;
    state_.wheelSpinRad[3] += dSpin * rearMult;

    const float betaRad{glm::radians(state_.slipAngleDeg)};
    state_.frontSteerVisualRad =
        std::clamp(-betaRad * 0.65f + steerInput * 0.15f, glm::radians(-26.0f), glm::radians(26.0f));
}

void ArcadeCar::Step(float dt, const CarControlInput& input, const TrackSpline& track, bool controlsLocked,
                     std::vector<SimEvent>& outEvents) {
    if (!track.IsBuilt() || !std::isfinite(dt) || dt <= 0.0f) {
        return;
    }

    const float safeDt{std::min(dt, 0.05f)};
    const float steer{std::isfinite(input.steer) ? std::clamp(input.steer, -1.0f, 1.0f) : 0.0f};
    const float throttle{
        controlsLocked ? 0.0f : (std::isfinite(input.throttle) ? std::clamp(input.throttle, 0.0f, 1.0f) : 0.0f)};
    const float brake{controlsLocked ? 0.0f
                                     : (std::isfinite(input.brake) ? std::clamp(input.brake, 0.0f, 1.0f) : 0.0f)};

    if (controlsLocked) {
        // Countdown revving RPM visual feedback without moving
        const float revInput{std::isfinite(input.throttle) ? std::clamp(input.throttle, 0.0f, 1.0f) : 0.0f};
        state_.rpm01 = glm::mix(state_.rpm01, 0.18f + 0.72f * revInput, std::clamp(safeDt * 12.0f, 0.0f, 1.0f));
        const TrackSample sample{track.EvaluateAtS(state_.s)};
        UpdateChassisTransform(sample, safeDt, steer, 0.0f);
        prevThrottle_ = revInput;
        return;
    }

    // Manual respawn hold (>= 0.6 s)
    if (input.respawnHeld) {
        respawnHoldTimer_ += safeDt;
        if (respawnHoldTimer_ >= 0.6f) {
            ResetToCenterline(track, 45.0f);
            prevThrottle_ = throttle;
            return;
        }
    } else {
        respawnHoldTimer_ = 0.0f;
    }

    if (wallImpactCooldown_ > 0.0f) {
        wallImpactCooldown_ = std::max(0.0f, wallImpactCooldown_ - safeDt);
    }
    if (closeWallBonusCooldown_ > 0.0f) {
        closeWallBonusCooldown_ = std::max(0.0f, closeWallBonusCooldown_ - safeDt);
    }
    if (curbBonusCooldown_ > 0.0f) {
        curbBonusCooldown_ = std::max(0.0f, curbBonusCooldown_ - safeDt);
    }
    state_.isBraking = (brake > 0.12f);
    if (state_.switchWindowTimer > 0.0f) {
        state_.switchWindowTimer = std::max(0.0f, state_.switchWindowTimer - safeDt);
        if (state_.switchWindowTimer <= 0.0f) {
            state_.comboMult = 1;
            lastDriftDir_ = 0;
        }
    }
    if (state_.exitBoostTimer > 0.0f) {
        state_.exitBoostTimer = std::max(0.0f, state_.exitBoostTimer - safeDt);
        if (state_.exitBoostTimer <= 0.0f) {
            state_.exitBoostTier = ExitBoostTier::None;
            state_.exitBoostBonusKmh = 0.0f;
            if (state_.driftState == DriftState::DriftExitBoost) {
                state_.driftState = DriftState::NormalGrip;
            }
        }
    }
    if (state_.boostPadTimer > 0.0f) {
        state_.boostPadTimer = std::max(0.0f, state_.boostPadTimer - safeDt);
    }

    // Nitro Boost activation & drain
    if ((input.boostPressed || input.boostHeld) && !state_.boostActive &&
        state_.boostPercent >= config_.boost.minActivationPercent) {
        state_.boostActive = true;
        outEvents.push_back(SimEvent{.type = SimEventType::BoostIgnite, .value0 = state_.boostPercent});
    }
    if (state_.boostActive) {
        state_.boostPercent = std::max(0.0f, state_.boostPercent - config_.boost.drainPerSec * safeDt);
        if (state_.boostPercent <= 0.01f) {
            state_.boostPercent = 0.0f;
            state_.boostActive = false;
        }
    }

    // Longitudinal dynamics
    float targetTopKmh{state_.boostActive ? config_.physics.topSpeedBoostKmh : config_.physics.topSpeedNormalKmh};
    if (state_.exitBoostTimer > 0.0f) {
        targetTopKmh = std::max(targetTopKmh, config_.physics.topSpeedNormalKmh + state_.exitBoostBonusKmh);
    }
    if (state_.boostPadTimer > 0.0f) {
        targetTopKmh = std::max(targetTopKmh, config_.physics.topSpeedBoostKmh);
    }
    if (state_.driftState == DriftState::ActiveDrift && !state_.boostActive) {
        targetTopKmh *= config_.drift.speedRetention;
    }

    const float vMaxMs{std::max(targetTopKmh * kKmhToMs, 1.0f)};
    const float prevSpeedMs{state_.speedMs};
    float accelMs2{0.0f};
    if (throttle > 0.01f || state_.boostActive || state_.boostPadTimer > 0.0f) {
        const float effThrottle{std::max(throttle, (state_.boostActive || state_.boostPadTimer > 0.0f) ? 1.0f : 0.0f)};
        const float ratio{std::clamp(state_.speedMs / vMaxMs, 0.0f, 1.25f)};
        if (ratio < 1.0f) {
            const float boostMult{(state_.boostActive || state_.boostPadTimer > 0.0f) ? 1.45f : 1.0f};
            accelMs2 = config_.physics.baseAccelMs2 * boostMult *
                       (1.0f - std::pow(ratio, config_.physics.accelCurveExponent)) * effThrottle;
        } else {
            // Soft aerodynamic drag above current top speed
            accelMs2 = -(state_.speedMs - vMaxMs) * 2.5f;
        }
    } else {
        accelMs2 = -config_.physics.coastDecelMs2;
    }

    if (brake > 0.01f) {
        accelMs2 -= config_.physics.brakeDecelMs2 * brake;
    }

    state_.speedMs =
        std::clamp(state_.speedMs + accelMs2 * safeDt, 0.0f, (config_.physics.topSpeedBoostKmh + 25.0f) * kKmhToMs);
    state_.speedKmh = state_.speedMs * kMsToKmh;

    // 6-speed automatic transmission with hysteresis
    const int32_t oldGear{state_.gear};
    int32_t newGear{oldGear};
    while (newGear < 6 && state_.speedKmh > config_.physics.gearTopSpeedsKmh[static_cast<size_t>(newGear - 1)]) {
        ++newGear;
    }
    while (newGear > 1 && state_.speedKmh < (config_.physics.gearTopSpeedsKmh[static_cast<size_t>(newGear - 2)] -
                                             config_.physics.gearDownHysteresisKmh)) {
        --newGear;
    }
    if (newGear != oldGear) {
        state_.gear = newGear;
        outEvents.push_back(SimEvent{.type = SimEventType::GearShift, .value0 = state_.speedKmh, .intVal = newGear});
    }
    const float gearLowKmh{(state_.gear <= 1) ? 0.0f
                                              : config_.physics.gearTopSpeedsKmh[static_cast<size_t>(state_.gear - 2)]};
    const float gearHighKmh{config_.physics.gearTopSpeedsKmh[static_cast<size_t>(state_.gear - 1)]};
    state_.rpm01 = std::clamp((state_.speedKmh - gearLowKmh) / std::max(gearHighKmh - gearLowKmh, 1.0f), 0.15f, 1.0f);

    // Drift FSM
    const bool throttleLift{(prevThrottle_ > 0.65f && throttle < 0.25f)};
    const bool driftTrigger{input.brakeTapped || throttleLift || input.driftHeld || input.driftPressed};
    const float maxBetaRad{glm::radians(config_.drift.maxAngleDeg)};
    const float minBetaRad{glm::radians(config_.drift.minAngleDeg)};

    auto bankDrift = [&](bool allowExitBoost) {
        const int32_t bankedPts{static_cast<int32_t>(std::lround(state_.pendingDriftPts * state_.comboMult))};
        if (bankedPts > 0) {
            state_.totalDriftPts += bankedPts;
            outEvents.push_back(SimEvent{
                .type = SimEventType::DriftBank,
                .value0 = static_cast<float>(bankedPts),
                .intVal = state_.comboMult,
            });
        }
        if (allowExitBoost && state_.driftTimer >= config_.drift.exitBoostTiersSec[0]) {
            size_t tierIdx{0};
            ExitBoostTier tier{ExitBoostTier::Mini};
            float boostBonusPct{4.0f};
            if (state_.driftTimer >= config_.drift.exitBoostTiersSec[2]) {
                tierIdx = 2;
                tier = ExitBoostTier::Ultra;
                boostBonusPct = 14.0f;
            } else if (state_.driftTimer >= config_.drift.exitBoostTiersSec[1]) {
                tierIdx = 1;
                tier = ExitBoostTier::Super;
                boostBonusPct = 8.0f;
            }
            state_.exitBoostTier = tier;
            state_.exitBoostBonusKmh = config_.drift.exitBoostSpeedKmh[tierIdx];
            state_.exitBoostTimer = config_.drift.exitBoostDurationSec[tierIdx];
            state_.speedMs += state_.exitBoostBonusKmh * kKmhToMs * 0.55f;
            state_.speedKmh = state_.speedMs * kMsToKmh;
            state_.boostPercent = std::min(100.0f, state_.boostPercent + boostBonusPct);
            state_.driftState = DriftState::DriftExitBoost;
            outEvents.push_back(SimEvent{
                .type = SimEventType::ExitBoost,
                .value0 = state_.exitBoostBonusKmh,
                .intVal = static_cast<int32_t>(tier),
            });
        } else {
            state_.driftState = DriftState::NormalGrip;
        }
        lastDriftDir_ = state_.driftDir;
        state_.switchWindowTimer = config_.drift.switchWindowSec;
        state_.driftDir = 0;
        state_.driftTimer = 0.0f;
        state_.pendingDriftPts = 0.0f;
    };

    if (state_.driftState == DriftState::NormalGrip || state_.driftState == DriftState::DriftExitBoost ||
        state_.driftState == DriftState::WallSlide) {
        if (state_.speedKmh >= config_.drift.minEntryKmh && std::abs(steer) >= config_.drift.minSteerToInitiate &&
            driftTrigger) {
            const int32_t newDir{(steer > 0.0f) ? 1 : -1};
            if (state_.switchWindowTimer > 0.0f && lastDriftDir_ != 0 && newDir == -lastDriftDir_) {
                state_.comboMult = std::min(config_.drift.maxComboMultiplier, state_.comboMult + 1);
                outEvents.push_back(SimEvent{.type = SimEventType::DriftSwitch, .intVal = state_.comboMult});
            } else if (state_.switchWindowTimer <= 0.0f) {
                state_.comboMult = 1;
            }
            state_.driftDir = newDir;
            state_.driftState = DriftState::DriftInitiation;
            state_.initiationTimer = config_.drift.initiationDurationSec;
            state_.driftTimer = 0.0f;
            state_.pendingDriftPts = 0.0f;
        }
    } else if (state_.driftState == DriftState::DriftInitiation) {
        state_.initiationTimer -= safeDt;
        if (state_.speedKmh < config_.drift.abortSpeedKmh) {
            state_.driftState = DriftState::NormalGrip;
            state_.driftDir = 0;
        } else if (state_.initiationTimer <= 0.0f) {
            state_.driftState = DriftState::ActiveDrift;
        }
    }

    // Steering & slip angle evolution
    const float speed01{std::clamp(state_.speedKmh / std::max(config_.physics.topSpeedNormalKmh, 1.0f), 0.0f, 1.0f)};
    float betaRad{WrapAnglePi(state_.yawRad - state_.velAngleRad)};

    if (state_.driftState == DriftState::DriftInitiation) {
        const float targetBeta{static_cast<float>(state_.driftDir) * minBetaRad};
        const float turnRate{static_cast<float>(state_.driftDir) * (0.28f + 0.30f * std::abs(steer))};
        state_.velAngleRad = WrapAnglePi(state_.velAngleRad + turnRate * safeDt);
        betaRad = Approach(betaRad, targetBeta, glm::radians(180.0f) * safeDt);
        state_.yawRad = WrapAnglePi(state_.velAngleRad + betaRad);
    } else if (state_.driftState == DriftState::ActiveDrift) {
        state_.driftTimer += safeDt;
        const float dirF{static_cast<float>(state_.driftDir)};
        // Steering into drift deepens angle toward maxAngleDeg; countersteering opens gently to ~16 deg
        const float signedSteer{steer * dirF};
        const float targetBetaMag{
            glm::mix(glm::radians(16.0f), maxBetaRad, std::clamp(signedSteer * 0.5f + 0.5f, 0.0f, 1.0f))};
        const float targetBeta{dirF * targetBetaMag};
        betaRad = std::clamp(Approach(betaRad, targetBeta, glm::radians(95.0f) * safeDt), -maxBetaRad, maxBetaRad);

        const float driftTurnRate{dirF * (0.08f + 0.46f * std::clamp(signedSteer * 0.5f + 0.5f, 0.0f, 1.0f))};
        state_.velAngleRad = WrapAnglePi(state_.velAngleRad + driftTurnRate * safeDt);
        state_.yawRad = WrapAnglePi(state_.velAngleRad + betaRad);

        // Drift score & boost charge economy
        const float angleFactor{std::clamp(std::abs(betaRad) / maxBetaRad, 0.3f, 1.0f)};
        float chargeBonus{1.0f};
        if (state_.closeToWall) {
            chargeBonus += config_.boost.closeWallChargeBonus;
        }
        if (state_.onCurb) {
            chargeBonus += config_.boost.curbChargeBonus;
        }
        state_.pendingDriftPts += (420.0f * angleFactor * (0.5f + 0.5f * speed01) * chargeBonus) * safeDt;
        if (!state_.boostActive) {
            state_.boostPercent = std::min(100.0f, state_.boostPercent + config_.boost.driftChargeBasePerSec *
                                                                             angleFactor * chargeBonus * safeDt);
        }

        // Exit condition: speed dropped too low, or strong countersteer/straighten without driftHeld
        const bool straightened{!input.driftHeld && signedSteer < -0.55f && state_.driftTimer > 0.25f};
        const bool releasedNeutral{!input.driftHeld && std::abs(steer) < 0.08f && state_.driftTimer > 0.30f};
        if (state_.speedKmh < config_.drift.abortSpeedKmh) {
            bankDrift(false);
        } else if (straightened || releasedNeutral) {
            bankDrift(true);
        }
    } else {
        // NormalGrip / DriftExitBoost / WallSlide
        const float gripTurnRate{steer * glm::mix(2.2f, 1.15f, speed01) * std::min(state_.speedMs / 6.0f, 1.0f)};
        state_.velAngleRad = WrapAnglePi(state_.velAngleRad + gripTurnRate * safeDt);
        betaRad = Approach(betaRad, 0.0f, glm::radians(140.0f) * safeDt);
        state_.yawRad = WrapAnglePi(state_.velAngleRad + betaRad);
    }

    state_.slipAngleDeg =
        glm::degrees(std::clamp(WrapAnglePi(state_.yawRad - state_.velAngleRad), -maxBetaRad, maxBetaRad));

    // Advance XZ position along velocity vector
    const float prevS{state_.s};
    const glm::vec3 velDir{ForwardXZ(state_.velAngleRad)};
    state_.worldPos.x += velDir.x * state_.speedMs * safeDt;
    state_.worldPos.z += velDir.z * state_.speedMs * safeDt;

    // Project onto TrackSpline (with hintS for overpass/figure-8 disambiguation)
    const TrackProjection proj{track.ProjectPoint(state_.worldPos, prevS)};
    state_.s = proj.s;
    state_.d = proj.d;
    state_.trackGroundY = proj.trackY;
    state_.carY = state_.trackGroundY; // v0.1 grounded; Airborne prep keeps carY & verticalVel separate

    const float halfRoad{proj.sample.width * 0.5f};
    const float maxD{std::max(1.0f, halfRoad - config_.physics.carHalfWidthM)};
    const float distToWall{std::max(0.0f, maxD - std::abs(state_.d))};
    state_.closeToWall = (distToWall < config_.boost.closeWallDistM);
    state_.onCurb = ((state_.d < -(halfRoad - 2.2f) && proj.sample.curbLeft) ||
                     (state_.d > (halfRoad - 2.2f) && proj.sample.curbRight));

    if (state_.driftState == DriftState::ActiveDrift) {
        if (state_.closeToWall && !state_.inWallSlide && closeWallBonusCooldown_ <= 0.0f) {
            closeWallBonusCooldown_ = 1.4f;
            state_.pendingDriftPts += 350.0f;
            outEvents.push_back(SimEvent{.type = SimEventType::CloseWallBonus, .value0 = 350.0f});
        }
        if (state_.onCurb && curbBonusCooldown_ <= 0.0f) {
            curbBonusCooldown_ = 1.2f;
            state_.pendingDriftPts += 150.0f;
            outEvents.push_back(SimEvent{.type = SimEventType::CurbBonus, .value0 = 150.0f});
        }
    }

    // Boost Pad check
    const int32_t padId{track.CheckBoostPad(prevS, state_.s, state_.d)};
    if (padId >= 0 && padId != state_.lastBoostPadId) {
        state_.lastBoostPadId = padId;
        state_.boostPercent = std::min(100.0f, state_.boostPercent + config_.boost.padChargePercent);
        state_.boostPadTimer = 0.8f;
        state_.speedMs = std::max(state_.speedMs, (config_.physics.topSpeedNormalKmh + 25.0f) * kKmhToMs);
        state_.speedKmh = state_.speedMs * kMsToKmh;
        outEvents.push_back(SimEvent{.type = SimEventType::BoostPad, .value0 = state_.boostPercent, .intVal = padId});
    } else if (padId < 0) {
        state_.lastBoostPadId = -1;
    }

    // WallSlide & Hard Impact resolution
    state_.inWallSlide = false;
    state_.wallHitAngleDeg = 0.0f;
    if (std::abs(state_.d) > maxD) {
        const float wallSign{(state_.d > 0.0f) ? 1.0f : -1.0f};
        state_.d = wallSign * maxD;
        state_.worldPos.x = proj.sample.pos.x + proj.sample.right.x * state_.d;
        state_.worldPos.z = proj.sample.pos.z + proj.sample.right.z * state_.d;
        state_.trackGroundY = proj.sample.pos.y + proj.sample.right.y * state_.d;
        state_.carY = state_.trackGroundY;

        const float tangentYaw{YawFromDirXZ(proj.sample.tangent)};
        const float hitAngleRad{std::abs(WrapAnglePi(state_.velAngleRad - tangentYaw))};
        const float hitAngleDeg{glm::degrees(hitAngleRad)};
        state_.wallHitAngleDeg = hitAngleDeg;
        state_.inWallSlide = true;

        // Align velocity parallel to track barrier
        state_.velAngleRad = LerpAngle(state_.velAngleRad, tangentYaw, 0.85f);
        if (hitAngleDeg > config_.wallSlide.softImpactMaxDeg && wallImpactCooldown_ <= 0.0f &&
            state_.speedKmh > 30.0f) {
            state_.speedMs *= config_.wallSlide.hardImpactSpeedMult;
            state_.speedKmh = state_.speedMs * kMsToKmh;
            wallImpactCooldown_ = 0.25f;
            if (state_.driftState == DriftState::ActiveDrift || state_.pendingDriftPts > 0.0f || state_.comboMult > 1) {
                state_.pendingDriftPts = 0.0f;
                state_.comboMult = 1;
                outEvents.push_back(SimEvent{.type = SimEventType::ComboLost, .value0 = hitAngleDeg});
            }
            state_.driftState = DriftState::WallSlide;
            state_.driftDir = 0;
            state_.yawRad = LerpAngle(state_.yawRad, tangentYaw, 0.65f);
            outEvents.push_back(
                SimEvent{.type = SimEventType::WallHardImpact, .value0 = hitAngleDeg, .value1 = state_.speedKmh});
        } else {
            // Soft scrape: preserve combo, gentle speed loss
            state_.speedMs *= std::max(0.0f, 1.0f - config_.wallSlide.softSpeedLossPerSec * safeDt);
            state_.speedKmh = state_.speedMs * kMsToKmh;
            if (state_.speedKmh > 25.0f) {
                outEvents.push_back(
                    SimEvent{.type = SimEventType::WallSoftScrape, .value0 = hitAngleDeg, .value1 = state_.speedKmh});
            }
        }

        // Anti-stuck check
        if (state_.speedKmh < 5.0f) {
            stuckTimer_ += safeDt;
            if (stuckTimer_ >= config_.wallSlide.respawnStuckSec) {
                ResetToCenterline(track, 45.0f);
                prevThrottle_ = throttle;
                return;
            }
        } else {
            stuckTimer_ = 0.0f;
        }
    } else {
        stuckTimer_ = 0.0f;
        if (state_.driftState == DriftState::WallSlide) {
            state_.driftState = DriftState::NormalGrip;
        }
    }

    const float actualAccel{(state_.speedMs - prevSpeedMs) / safeDt};
    UpdateChassisTransform(proj.sample, safeDt, steer, actualAccel);
    prevThrottle_ = throttle;
}

} // namespace racer::sim
