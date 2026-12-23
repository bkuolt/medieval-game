/**
 * @file ArcadeCar.cpp
 * @brief 120 Hz arcade drift vehicle physics with decoupled chassis/wheel suspension, Ackermann steering,
 *        slope gravity, Airborne detection, slipstream, and wet grip.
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

[[nodiscard]] float ExpSmooth(float a, float b, float rate, float dt) noexcept {
    return a + (b - a) * (1.0f - std::exp(-std::max(rate, 0.0f) * std::max(dt, 0.0f)));
}

[[nodiscard]] float SmoothStep01(float edge0, float edge1, float x) noexcept {
    const float denom{edge1 - edge0};
    if (std::abs(denom) < 1e-6f) {
        return (x >= edge1) ? 1.0f : 0.0f;
    }
    const float t{std::clamp((x - edge0) / denom, 0.0f, 1.0f)};
    return t * t * (3.0f - 2.0f * t);
}

[[nodiscard]] float EvaluateTorqueNm(float rpm01, float peakNm) noexcept {
    if (rpm01 <= 0.68f) {
        return peakNm * glm::mix(0.62f, 1.00f, SmoothStep01(0.15f, 0.68f, rpm01));
    }
    return peakNm * glm::mix(1.00f, 0.86f, SmoothStep01(0.84f, 1.00f, rpm01));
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

float ArcadeCar::EvaluateTrackPuddleMask(float x, float z, float rainIntensity) noexcept {
    if (rainIntensity <= 0.01f) {
        return 0.0f;
    }
    auto hash21 = [](float px, float pz) noexcept -> float {
        const float v{std::sin(px * 127.1f + pz * 311.7f) * 43758.5453123f};
        return v - std::floor(v);
    };
    auto vnoise = [&](float px, float pz) noexcept -> float {
        const float ix{std::floor(px)};
        const float iz{std::floor(pz)};
        const float fx{px - ix};
        const float fz{pz - iz};
        const float ux{fx * fx * (3.0f - 2.0f * fx)};
        const float uz{fz * fz * (3.0f - 2.0f * fz)};
        const float a{hash21(ix, iz)};
        const float b{hash21(ix + 1.0f, iz)};
        const float c{hash21(ix, iz + 1.0f)};
        const float d{hash21(ix + 1.0f, iz + 1.0f)};
        return glm::mix(glm::mix(a, b, ux), glm::mix(c, d, ux), uz);
    };
    float val{0.0f};
    float amp{0.5f};
    float px{x * 0.14f};
    float pz{z * 0.14f};
    for (int i{0}; i < 4; ++i) {
        val += amp * vnoise(px, pz);
        const float nx{px * 2.03f + 13.7f};
        const float nz{pz * 2.03f + 29.3f};
        px = nx;
        pz = nz;
        amp *= 0.5f;
    }
    const float thr{glm::mix(0.74f, 0.38f, std::clamp(rainIntensity, 0.0f, 1.5f) * 0.66f)};
    const float t{std::clamp((val - thr) / 0.16f, 0.0f, 1.0f)};
    return t * t * (3.0f - 2.0f * t);
}

void ArcadeCar::ApplyRearEndImpulse(float deltaSpeedMs, float pitchKickRad) noexcept {
    vForward_ =
        std::clamp(vForward_ + deltaSpeedMs, -38.0f * kKmhToMs, (config_.physics.topSpeedBoostKmh + 30.0f) * kKmhToMs);
    state_.speedMs = std::min(std::hypot(vForward_, vLateral_), (config_.physics.topSpeedBoostKmh + 30.0f) * kKmhToMs);
    state_.speedKmh = state_.speedMs * kMsToKmh;
    state_.vForwardMs = vForward_;
    state_.vLateralMs = vLateral_;
    pitchSpring_.velocity += pitchKickRad * 14.0f;
}

void ArcadeCar::AddBonusPointsAndBoost(int32_t pts, float boostPct) noexcept {
    if (pts > 0) {
        state_.totalDriftPts += pts;
        if (pts == 350) {
            ++state_.nearMissCount;
        }
    }
    if (boostPct > 0.0f) {
        state_.boostPercent = std::min(100.0f, state_.boostPercent + boostPct);
    }
}

void ArcadeCar::RefreshDriftComboWindow() noexcept {
    state_.switchWindowTimer = std::max(state_.switchWindowTimer, config_.drift.switchWindowSec);
}

void ArcadeCar::Reset(const CarConfig& config, const TrackSpline& track, float startS, float startD) noexcept {
    config_ = config;
    state_ = ArcadeCarState{};
    prevThrottle_ = 0.0f;
    wallImpactCooldown_ = 0.0f;
    closeWallBonusCooldown_ = 0.0f;
    curbBonusCooldown_ = 0.0f;
    stuckTimer_ = 0.0f;
    respawnHoldTimer_ = 0.0f;
    reverseHoldTimer_ = 0.0f;
    puddleSplashCooldown_ = 0.0f;
    apexCooldown_ = 0.0f;
    boostTapWindow_ = 0.0f;
    lastDriftDir_ = 0;
    smoothedTurnRate_ = 0.0f;
    yawRate_ = 0.0f;
    vForward_ = 0.0f;
    vLateral_ = 0.0f;
    filteredAx_ = 0.0f;
    filteredAy_ = 0.0f;
    shiftCutTimer_ = 0.0f;
    shiftPitchKick_ = 0.0f;
    slipstreamStrength_ = 0.0f;
    wheelAirSpinRate_ = 0.0f;
    landingReboundTimer_ = 0.0f;
    pitchSpring_.Reset();
    rollSpring_.Reset();
    heaveSpring_.Reset();
    steerSpring_.Reset();
    for (auto& ws : wheelSprings_) {
        ws.Reset();
    }

    const float ws{track.WrapS(startS)};
    const TrackSample sample{track.EvaluateAtS(ws)};
    const float clampedD{std::clamp(startD, -(sample.width * 0.5f - config_.physics.carHalfWidthM - 0.5f),
                                    (sample.width * 0.5f - config_.physics.carHalfWidthM - 0.5f))};
    state_.s = ws;
    state_.d = clampedD;
    state_.worldPos = sample.pos + sample.right * clampedD;
    state_.trackGroundY = state_.worldPos.y;
    state_.carY = state_.trackGroundY;
    prevTrackY_ = state_.trackGroundY;
    prevGroundSlopeVel_ = 0.0f;
    state_.verticalVel = 0.0f;
    state_.yawRad = YawFromDirXZ(sample.tangent);
    state_.velAngleRad = state_.yawRad;
    state_.gear = 1;
    state_.comboMult = 1;
    const float fzTot{config_.physics.massKg * 9.81f};
    const float fzF{0.5f * fzTot * config_.physics.frontWeightBias};
    const float fzR{0.5f * fzTot * (1.0f - config_.physics.frontWeightBias)};
    state_.wheelLoadN = {fzF, fzF, fzR, fzR};
    UpdateChassisTransform(sample, 1.0f / 120.0f, 0.0f, 0.0f);
}

void ArcadeCar::ApplyStartBoostImpulse(float impulseKmh) noexcept {
    if (!std::isfinite(impulseKmh) || impulseKmh <= 0.0f) {
        return;
    }
    const float dv{impulseKmh * kKmhToMs};
    vForward_ += dv;
    state_.speedMs = std::hypot(vForward_, vLateral_);
    state_.speedKmh = state_.speedMs * kMsToKmh;
    state_.vForwardMs = vForward_;
    state_.vLateralMs = vLateral_;
    state_.exitBoostTier = ExitBoostTier::Super;
    state_.exitBoostTimer = 0.7f;
    state_.exitBoostBonusKmh = impulseKmh;
}

void ArcadeCar::ApplyExternalBump(float deltaD, float speedLossFrac, const TrackSpline& track) noexcept {
    if (!track.IsBuilt()) {
        return;
    }
    const TrackSample sample{track.EvaluateAtS(state_.s)};
    const float maxD{std::max(1.0f, sample.width * 0.5f - config_.physics.carHalfWidthM)};
    state_.d = std::clamp(state_.d + deltaD, -maxD, maxD);
    state_.worldPos.x = sample.pos.x + sample.right.x * state_.d;
    state_.worldPos.z = sample.pos.z + sample.right.z * state_.d;
    const float keep{std::clamp(1.0f - speedLossFrac, 0.7f, 1.0f)};
    vForward_ *= keep;
    vLateral_ *= keep;
    state_.speedMs = std::hypot(vForward_, vLateral_);
    state_.speedKmh = state_.speedMs * kMsToKmh;
    state_.vForwardMs = vForward_;
    state_.vLateralMs = vLateral_;
    rollSpring_.velocity += (deltaD > 0.0f ? -1.4f : 1.4f);
}

void ArcadeCar::ApplyLateralImpulse(float deltaVLatMs, float yawKickRadSec) noexcept {
    if (!std::isfinite(deltaVLatMs) || !std::isfinite(yawKickRadSec)) {
        return;
    }
    vLateral_ = std::clamp(vLateral_ + deltaVLatMs, -25.0f, 25.0f);
    yawRate_ = std::clamp(yawRate_ + yawKickRadSec, -6.0f, 6.0f);
    state_.speedMs = std::min(std::hypot(vForward_, vLateral_), (config_.physics.topSpeedBoostKmh + 44.0f) * kKmhToMs);
    state_.speedKmh = state_.speedMs * kMsToKmh;
    state_.vForwardMs = vForward_;
    state_.vLateralMs = vLateral_;
    state_.yawRateRadSec = yawRate_;
}

void ArcadeCar::ResetToCenterline(const TrackSpline& track, float resetSpeedKmh) noexcept {
    const TrackSample sample{track.EvaluateAtS(state_.s)};
    state_.d = 0.0f;
    state_.worldPos = sample.pos;
    state_.trackGroundY = sample.pos.y;
    state_.carY = sample.pos.y;
    prevTrackY_ = sample.pos.y;
    prevGroundSlopeVel_ = 0.0f;
    state_.verticalVel = 0.0f;
    state_.airTimeSec = 0.0f;
    state_.isAirborne = false;
    state_.yawRad = YawFromDirXZ(sample.tangent);
    state_.velAngleRad = state_.yawRad;
    state_.slipAngleDeg = 0.0f;
    vForward_ = resetSpeedKmh * kKmhToMs;
    vLateral_ = 0.0f;
    yawRate_ = 0.0f;
    filteredAx_ = 0.0f;
    filteredAy_ = 0.0f;
    shiftCutTimer_ = 0.0f;
    shiftPitchKick_ = 0.0f;
    state_.speedMs = std::abs(vForward_);
    state_.speedKmh = resetSpeedKmh;
    state_.vForwardMs = vForward_;
    state_.vLateralMs = vLateral_;
    state_.yawRateRadSec = 0.0f;
    state_.longitudinalG = 0.0f;
    state_.lateralG = 0.0f;
    state_.gearShiftCutTimer = 0.0f;
    state_.driftState = DriftState::NormalGrip;
    state_.driftDir = 0;
    state_.driftTimer = 0.0f;
    state_.pendingDriftPts = 0.0f;
    state_.comboMult = 1;
    state_.inWallSlide = false;
    stuckTimer_ = 0.0f;
    respawnHoldTimer_ = 0.0f;
    smoothedTurnRate_ = 0.0f;
    const float fzTot{config_.physics.massKg * 9.81f};
    const float fzF{0.5f * fzTot * config_.physics.frontWeightBias};
    const float fzR{0.5f * fzTot * (1.0f - config_.physics.frontWeightBias)};
    state_.wheelLoadN = {fzF, fzF, fzR, fzR};
    UpdateChassisTransform(sample, 1.0f / 120.0f, 0.0f, 0.0f);
}

void ArcadeCar::UpdateChassisTransform(const TrackSample& sample, float dt, float steerInput, float accelMs2) noexcept {
    // 1. Sprung chassis pitch (+2.6 deg brake dive / -2.1 deg boost squat), roll (+-3.8 deg), and heave
    float targetPitch{std::clamp(-accelMs2 * 0.0018f, glm::radians(-2.1f), glm::radians(2.6f))};
    if (state_.isBraking && state_.speedKmh > 15.0f) {
        targetPitch = std::max(targetPitch, glm::radians(2.4f));
    } else if (state_.boostActive) {
        targetPitch = std::min(targetPitch, glm::radians(-2.1f));
    }
    const float speedNorm{std::clamp(state_.speedKmh / 200.0f, 0.0f, 1.15f)};
    const float lateralFactor{
        std::clamp(steerInput * speedNorm + glm::radians(state_.slipAngleDeg) * 0.70f, -1.0f, 1.0f)};
    const float targetRoll{std::clamp(lateralFactor * glm::radians(3.8f), glm::radians(-3.8f), glm::radians(3.8f))};

    float targetHeave{state_.onCurb ? (0.022f * std::sin(state_.s * 4.5f)) : 0.0f};
    if (landingReboundTimer_ > 0.0f) {
        targetHeave -= 0.065f * (landingReboundTimer_ / 0.22f);
    }

    state_.chassisPitchRad = pitchSpring_.Step(targetPitch, 68.0f, 13.5f, dt);
    state_.chassisRollRad = rollSpring_.Step(targetRoll, 74.0f, 14.0f, dt);
    state_.chassisHeaveM = heaveSpring_.Step(targetHeave, 145.0f, 19.5f, dt);

    // Keep wrapperRoot squarely on carY (NO chassis heave on wrapperRoot so wheels never sink!)
    state_.worldPos.y = state_.carY;

    // Unsprung ground orientation (aligns to banked track up + yaw)
    const glm::vec3 trackUp{state_.isAirborne ? glm::vec3{0.0f, 1.0f, 0.0f} : sample.up};
    const glm::vec3 fwdFlat{ForwardXZ(state_.yawRad)};
    const glm::vec3 rightProj{glm::normalize(glm::cross(fwdFlat, trackUp))};
    const glm::vec3 fwdProj{glm::normalize(glm::cross(trackUp, rightProj))};
    glm::mat3 basis{rightProj, trackUp, -fwdProj};
    state_.groundRot = glm::normalize(glm::quat_cast(basis));

    // Combined chassisRot retained for camera/tests compatibility
    const glm::quat pitchQuat{glm::angleAxis(state_.chassisPitchRad, glm::vec3{1.0f, 0.0f, 0.0f})};
    const glm::quat rollQuat{glm::angleAxis(state_.chassisRollRad, glm::vec3{0.0f, 0.0f, 1.0f})};
    state_.chassisRot = glm::normalize(state_.groundRot * pitchQuat * rollQuat);

    // 2. Four independent wheel suspension struts (curb hits, axle-delayed bridge joints, airborne droop, rebound)
    const bool curbLeftSide{state_.onCurb && state_.d < 0.0f};
    const bool curbRightSide{state_.onCurb && state_.d > 0.0f};
    const float curbRipple{0.035f + 0.025f * std::abs(std::sin(state_.s * 5.2f))};
    const float axleDelayS{config_.physics.wheelbaseM};
    const float sFront{state_.s + axleDelayS * 0.5f};
    const float sRear{state_.s - axleDelayS * 0.5f};
    auto bridgeJointBump = [&](float sAxle) noexcept -> float {
        if (!sample.isElevatedBridge) {
            return 0.0f;
        }
        float modS{std::fmod(sAxle, 32.0f)};
        if (modS < 0.0f) {
            modS += 32.0f;
        }
        return std::exp(-(modS * modS) / 0.18f) * 0.022f;
    };
    const float jointFront{bridgeJointBump(sFront)};
    const float jointRear{bridgeJointBump(sRear)};
    for (size_t i{0}; i < 4u; ++i) {
        const bool isLeft{(i == 0u || i == 2u)};
        const bool isFront{(i == 0u || i == 1u)};
        float targetY{0.0f};
        if (state_.isAirborne) {
            targetY = -0.09f; // Full suspension droop in mid-air
        } else {
            if ((isLeft && curbLeftSide) || (!isLeft && curbRightSide)) {
                targetY += curbRipple;
            }
            targetY += isFront ? jointFront : jointRear;
            if (landingReboundTimer_ > 0.0f) {
                targetY += 0.075f * (landingReboundTimer_ / 0.22f);
            }
        }
        state_.wheelOffsetY[i] = std::clamp(wheelSprings_[i].Step(targetY, 210.0f, 21.0f, dt), -0.10f, 0.085f);
    }

    // 3. Smoothed front steering with speed-sensitivity (+-28 deg low -> +-14 deg Vmax), drift countersteer & Ackermann
    const float betaRad{glm::radians(state_.slipAngleDeg)};
    const float speed01{std::clamp(state_.speedKmh / std::max(config_.physics.topSpeedNormalKmh, 1.0f), 0.0f, 1.0f)};
    const float maxSteerRad{glm::mix(glm::radians(28.0f), glm::radians(14.0f), speed01)};
    float rawTargetSteer{0.0f};
    if (state_.driftState == DriftState::ActiveDrift || state_.driftState == DriftState::DriftInitiation) {
        rawTargetSteer = std::clamp(-betaRad * 0.85f + steerInput * 0.25f, -glm::radians(28.0f), glm::radians(28.0f));
    } else {
        rawTargetSteer = steerInput * maxSteerRad;
    }
    state_.frontSteerVisualRad = ExpSmooth(state_.frontSteerVisualRad, rawTargetSteer, 18.0f, dt);

    // Ackermann geometry: inner wheel turns 1.12x, outer wheel turns 0.90x
    if (state_.frontSteerVisualRad > 0.0f) {
        // Turning right: FR is inner, FL is outer
        state_.wheelSteerRad[0] = state_.frontSteerVisualRad * 0.90f;
        state_.wheelSteerRad[1] = state_.frontSteerVisualRad * 1.12f;
    } else {
        // Turning left: FL is inner, FR is outer
        state_.wheelSteerRad[0] = state_.frontSteerVisualRad * 1.12f;
        state_.wheelSteerRad[1] = state_.frontSteerVisualRad * 0.90f;
    }
    state_.wheelSteerRad[2] = 0.0f;
    state_.wheelSteerRad[3] = 0.0f;

    // Subtle dynamic cornering camber
    const float dynCamber{lateralFactor * 0.025f};
    state_.wheelCamberRad[0] = -0.035f + dynCamber;
    state_.wheelCamberRad[1] = 0.035f + dynCamber;
    state_.wheelCamberRad[2] = -0.042f + dynCamber * 0.5f;
    state_.wheelCamberRad[3] = 0.042f + dynCamber * 0.5f;

    // 4. Physical wheel spin (rear slip 1.38x in boost/drift, ABS brake 0.62x, airborne coast-down, wrapped [0, 2pi))
    const float wheelRadius{std::max(config_.physics.wheelRadiusM, 0.1f)};
    const float spinSign{state_.isReversing ? -1.0f : 1.0f};
    if (state_.isAirborne) {
        wheelAirSpinRate_ *= std::pow(0.32f, dt);
        for (size_t i{0}; i < 4u; ++i) {
            state_.wheelSpinRad[i] += wheelAirSpinRate_ * dt;
        }
    } else {
        const float baseOmega{(state_.speedMs / wheelRadius) * spinSign};
        wheelAirSpinRate_ = baseOmega;
        float frontMult{1.0f};
        float rearMult{(state_.driftState == DriftState::ActiveDrift || state_.boostActive) ? 1.38f : 1.0f};
        if (state_.isBraking && state_.speedKmh > 12.0f && !state_.isReversing) {
            const float absPulse{0.62f + 0.16f * std::sin(state_.s * 8.0f)};
            frontMult = absPulse;
            rearMult = absPulse;
        }
        state_.wheelSpinRad[0] += baseOmega * frontMult * dt;
        state_.wheelSpinRad[1] += baseOmega * frontMult * dt;
        state_.wheelSpinRad[2] += baseOmega * rearMult * dt;
        state_.wheelSpinRad[3] += baseOmega * rearMult * dt;
    }
    constexpr float kTwoPi{glm::two_pi<float>()};
    for (float& spin : state_.wheelSpinRad) {
        spin = std::fmod(spin, kTwoPi);
        if (spin < 0.0f) {
            spin += kTwoPi;
        }
    }

    // Active rear wing pitch (-4 deg low-drag > 210 km/h vs +26 deg airbrake)
    const float targetWingRad{(state_.isBraking && state_.speedKmh > 60.0f && !state_.isReversing)
                                  ? glm::radians(26.0f)
                                  : ((state_.speedKmh > 210.0f) ? glm::radians(-4.0f) : glm::radians(4.0f))};
    state_.activeAeroPitchRad = ExpSmooth(state_.activeAeroPitchRad, targetWingRad, 10.0f, dt);

    // Brake disc heat build-up & convective airflow cooling
    if (state_.isBraking && state_.speedKmh > 120.0f && !state_.isReversing) {
        state_.brakeHeat01 = std::min(1.0f, state_.brakeHeat01 + 1.15f * dt);
    } else {
        const float coolRate{0.18f + 0.0032f * state_.speedKmh};
        state_.brakeHeat01 = std::max(0.0f, state_.brakeHeat01 - coolRate * dt);
    }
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

    state_.slipstreamStrength = slipstreamStrength_;

    if (controlsLocked) {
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
    if (landingReboundTimer_ > 0.0f) {
        landingReboundTimer_ = std::max(0.0f, landingReboundTimer_ - safeDt);
    }
    if (puddleSplashCooldown_ > 0.0f) {
        puddleSplashCooldown_ = std::max(0.0f, puddleSplashCooldown_ - safeDt);
    }
    if (apexCooldown_ > 0.0f) {
        apexCooldown_ = std::max(0.0f, apexCooldown_ - safeDt);
    }
    if (boostTapWindow_ > 0.0f) {
        boostTapWindow_ = std::max(0.0f, boostTapWindow_ - safeDt);
    }
    if (shiftCutTimer_ > 0.0f) {
        shiftCutTimer_ = std::max(0.0f, shiftCutTimer_ - safeDt);
    }
    state_.gearShiftCutTimer = shiftCutTimer_;
    if (shiftPitchKick_ > 0.0f) {
        shiftPitchKick_ = std::max(0.0f, shiftPitchKick_ - safeDt);
    }
    if (state_.backfireTimer > 0.0f) {
        state_.backfireTimer = std::max(0.0f, state_.backfireTimer - safeDt);
    }
    state_.isBraking = (brake > 0.12f);

    // Reverse gear FSM (hold brake while stopped >= 0.18 s)
    if (!state_.isAirborne && state_.speedKmh < 3.5f && brake > 0.25f && throttle < 0.10f) {
        reverseHoldTimer_ += safeDt;
        if (reverseHoldTimer_ >= 0.18f) {
            state_.isReversing = true;
        }
    } else if (throttle > 0.15f || state_.isAirborne) {
        reverseHoldTimer_ = 0.0f;
        if (state_.speedKmh < 6.0f || throttle > 0.25f) {
            state_.isReversing = false;
        }
    } else {
        reverseHoldTimer_ = 0.0f;
    }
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

    // Nitro Boost & Turbo-Overdrive activation (double-tap or hold >= 80%)
    if (input.boostPressed && !state_.boostActive && state_.boostPercent >= config_.boost.minActivationPercent) {
        state_.boostActive = true;
        state_.isOverdrive = (state_.boostPercent >= 80.0f && boostTapWindow_ > 0.0f);
        state_.backfireTimer = 0.09f;
        boostTapWindow_ = 0.35f;
        outEvents.push_back(SimEvent{.type = state_.isOverdrive ? SimEventType::OverdriveIgnite
                                                                : SimEventType::BoostIgnite,
                                     .value0 = state_.boostPercent});
    } else if (input.boostHeld && !state_.boostActive && state_.boostPercent >= config_.boost.minActivationPercent) {
        state_.boostActive = true;
        state_.isOverdrive = (state_.boostPercent >= 80.0f);
        state_.backfireTimer = 0.09f;
        outEvents.push_back(SimEvent{.type = state_.isOverdrive ? SimEventType::OverdriveIgnite
                                                                : SimEventType::BoostIgnite,
                                     .value0 = state_.boostPercent});
    }
    if (state_.boostActive) {
        const float drain{config_.boost.drainPerSec * (state_.isOverdrive ? 1.25f : 1.0f)};
        state_.boostPercent = std::max(0.0f, state_.boostPercent - drain * safeDt);
        if (state_.boostPercent <= 0.01f) {
            state_.boostPercent = 0.0f;
            state_.boostActive = false;
            state_.isOverdrive = false;
        }
    }

    // Slipstream bonus (+18 km/h top speed, +22% accel, +9%/s boost charge)
    if (slipstreamStrength_ > 0.1f && !state_.boostActive) {
        state_.boostPercent = std::min(100.0f, state_.boostPercent + 9.0f * slipstreamStrength_ * safeDt);
    }

    // Road sampling, puddles, rubbered line & dynamic 4-wheel loads (Fz[0..3])
    const TrackSample curSample{track.EvaluateAtS(state_.s)};
    state_.inTunnel = curSample.isTunnel;
    const float m{std::max(config_.physics.massKg, 200.0f)};
    constexpr float kG{9.81f};
    const float wheelRadius{std::max(config_.physics.wheelRadiusM, 0.1f)};
    const float rainLevel{std::clamp((1.0f - wetGripFactor_) / 0.14f, 0.0f, 1.0f)};
    const glm::vec3 carRightW{RightXZ(state_.yawRad)};
    const glm::vec3 posL{state_.worldPos - carRightW * (config_.physics.trackWidthM * 0.5f)};
    const glm::vec3 posR{state_.worldPos + carRightW * (config_.physics.trackWidthM * 0.5f)};
    const float puddleL{(!state_.isAirborne && rainLevel > 0.05f)
                            ? EvaluateTrackPuddleMask(posL.x, posL.z, rainLevel)
                            : 0.0f};
    const float puddleR{(!state_.isAirborne && rainLevel > 0.05f)
                            ? EvaluateTrackPuddleMask(posR.x, posR.z, rainLevel)
                            : 0.0f};
    const float puddle{std::max(puddleL, puddleR)};
    const bool aquaplaning{(rainLevel > 0.05f && puddle > 0.38f && !state_.isAirborne && state_.speedKmh > 60.0f)};
    if (aquaplaning && puddleSplashCooldown_ <= 0.0f) {
        puddleSplashCooldown_ = 0.38f;
        outEvents.push_back(SimEvent{.type = SimEventType::PuddleSplash, .value0 = puddle, .value1 = state_.speedKmh});
    }

    const float halfRoad{curSample.width * 0.5f};
    const bool inRunoff{(!state_.isAirborne && curSample.runoffWidthM > 0.1f &&
                         std::abs(state_.d) > (halfRoad - 0.5f))};
    const bool curbLeftSide{!state_.isAirborne && state_.d < -(halfRoad - 2.2f) && curSample.curbLeft};
    const bool curbRightSide{!state_.isAirborne && state_.d > (halfRoad - 2.2f) && curSample.curbRight};

    // Rubbered racing line grip bonus (dry) / slick penalty (wet)
    const float idealU{0.5f - std::clamp(curSample.curvature * 8.5f, -0.34f, 0.34f)};
    const float carU{std::clamp(state_.d / std::max(curSample.width, 1.0f) + 0.5f, 0.0f, 1.0f)};
    const float lineGauss{std::exp(-std::pow((carU - idealU) / 0.14f, 2.0f))};
    const float rubberGrip{(rainLevel < 0.25f) ? (1.0f + 0.045f * lineGauss) : (1.0f - 0.06f * lineGauss)};

    const float muL{config_.physics.tireGripMu * wetGripFactor_ * rubberGrip *
                    (puddleL > 0.38f ? 0.58f : 1.0f) * (curbLeftSide ? 0.90f : 1.0f) * (inRunoff ? 0.56f : 1.0f)};
    const float muR{config_.physics.tireGripMu * wetGripFactor_ * rubberGrip *
                    (puddleR > 0.38f ? 0.58f : 1.0f) * (curbRightSide ? 0.90f : 1.0f) * (inRunoff ? 0.56f : 1.0f)};
    const float muMean{0.5f * (muL + muR)};
    const float puddleDragL{(aquaplaning && puddleL > 0.38f) ? 1850.0f * (puddleL - 0.38f) : 0.0f};
    const float puddleDragR{(aquaplaning && puddleR > 0.38f) ? 1850.0f * (puddleR - 0.38f) : 0.0f};

    // Step A: Dynamic 4-wheel normal loads (Fz[0..3]: FL, FR, RL, RR)
    const float vFPos{std::max(vForward_, 0.0f)};
    const float aeroDown{0.5f * 1.225f * config_.physics.downforceAreaClA * vFPos * vFPos};
    const float bankCos{state_.isAirborne ? 0.0f : std::clamp(curSample.up.y, 0.55f, 1.0f)};
    const float fzTotal{m * kG * bankCos + aeroDown};
    const float dFzLong{m * filteredAx_ * (config_.physics.cgHeightM / config_.physics.wheelbaseM)};
    const float dFzLat{m * filteredAy_ * (config_.physics.cgHeightM / config_.physics.trackWidthM)};
    const float fzFrontAxle{std::max(400.0f, fzTotal * config_.physics.frontWeightBias + aeroDown * 0.38f - dFzLong)};
    const float fzRearAxle{
        std::max(400.0f, fzTotal * (1.0f - config_.physics.frontWeightBias) + aeroDown * 0.62f + dFzLong)};
    const float dFzLatF{dFzLat * 0.54f};
    const float dFzLatR{dFzLat * 0.46f};
    state_.wheelLoadN[0] = state_.isAirborne ? 0.0f : std::max(200.0f, 0.5f * fzFrontAxle + dFzLatF);
    state_.wheelLoadN[1] = state_.isAirborne ? 0.0f : std::max(200.0f, 0.5f * fzFrontAxle - dFzLatF);
    state_.wheelLoadN[2] = state_.isAirborne ? 0.0f : std::max(200.0f, 0.5f * fzRearAxle + dFzLatR);
    state_.wheelLoadN[3] = state_.isAirborne ? 0.0f : std::max(200.0f, 0.5f * fzRearAxle - dFzLatR);

    float targetTopKmh{state_.boostActive ? (config_.physics.topSpeedBoostKmh + (state_.isOverdrive ? 14.0f : 0.0f))
                                          : config_.physics.topSpeedNormalKmh};
    targetTopKmh += 18.0f * slipstreamStrength_;
    if (state_.exitBoostTimer > 0.0f) {
        targetTopKmh = std::max(targetTopKmh, config_.physics.topSpeedNormalKmh + state_.exitBoostBonusKmh);
    }
    if (state_.boostPadTimer > 0.0f) {
        targetTopKmh = std::max(targetTopKmh, config_.physics.topSpeedBoostKmh);
    }
    if (state_.driftState == DriftState::ActiveDrift && !state_.boostActive) {
        targetTopKmh *= config_.drift.speedRetention;
    }

    const float prevSpeedMs{state_.speedMs};

    // 6-speed automatic or manual transmission with hysteresis (or Reverse = -1)
    if (state_.isReversing) {
        state_.gear = -1;
        state_.rpm01 = std::clamp(std::abs(vForward_) * kMsToKmh / 38.0f, 0.15f, 0.90f);
    } else {
        const int32_t oldGear{std::max(1, state_.gear)};
        int32_t newGear{oldGear};
        if (config_.physics.manualGearbox) {
            if (input.shiftUpPressed && newGear < 6) {
                ++newGear;
            } else if (input.shiftDownPressed && newGear > 1) {
                --newGear;
            }
        } else {
            while (newGear < 6 &&
                   state_.speedKmh > config_.physics.gearTopSpeedsKmh[static_cast<size_t>(newGear - 1)]) {
                ++newGear;
            }
            while (newGear > 1 && state_.speedKmh < (config_.physics.gearTopSpeedsKmh[static_cast<size_t>(newGear - 2)] -
                                                     config_.physics.gearDownHysteresisKmh)) {
                --newGear;
            }
        }
        if (newGear != oldGear) {
            state_.gear = newGear;
            state_.backfireTimer = 0.09f;
            if (newGear > oldGear) {
                shiftCutTimer_ = 0.055f;
                shiftPitchKick_ = 0.08f;
                pitchSpring_.velocity += glm::radians(11.0f);
            }
            outEvents.push_back(SimEvent{.type = SimEventType::GearShift, .value0 = state_.speedKmh, .intVal = newGear});
        } else if (state_.gear < 1) {
            state_.gear = 1;
        }
        const float gearLowKmh{(state_.gear <= 1) ? 0.0f
                                                  : config_.physics.gearTopSpeedsKmh[static_cast<size_t>(state_.gear - 2)]};
        const float gearHighKmh{config_.physics.gearTopSpeedsKmh[static_cast<size_t>(state_.gear - 1)]};
        state_.rpm01 = std::clamp((state_.speedKmh - gearLowKmh) / std::max(gearHighKmh - gearLowKmh, 1.0f), 0.15f, 1.0f);
    }

    // Throttle-lift backfire pop & turbo flutter at high RPM
    if (prevThrottle_ > 0.72f && throttle < 0.16f && state_.rpm01 > 0.78f && !state_.isReversing &&
        state_.backfireTimer <= 0.0f) {
        state_.backfireTimer = 0.09f;
        outEvents.push_back(SimEvent{.type = SimEventType::ThrottleLiftPop, .value0 = state_.rpm01});
    }

    // Drift FSM (seamless 0.11s initiation & smooth ActiveDrift; throttle-lift only drifts on decisive turn-in)
    const bool throttleLift{(prevThrottle_ > 0.65f && throttle < 0.25f && std::abs(steer) >= 0.55f && brake < 0.2f)};
    const bool driftTrigger{input.brakeTapped || throttleLift || input.driftHeld || input.driftPressed};
    const float maxBetaRad{glm::radians(config_.drift.maxAngleDeg)};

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
            vForward_ += state_.exitBoostBonusKmh * kKmhToMs * 0.55f;
            state_.speedMs = std::hypot(vForward_, vLateral_);
            state_.speedKmh = state_.speedMs * kMsToKmh;
            state_.boostPercent = std::min(100.0f, state_.boostPercent + boostBonusPct);
            state_.driftState = DriftState::DriftExitBoost;
            state_.backfireTimer = 0.09f;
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

    if (!state_.isAirborne) {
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
                state_.initiationTimer = std::min(config_.drift.initiationDurationSec, 0.11f);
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
    }

    // Step B: Powertrain (torque curve + gearbox + soft top-speed limiter + aero drag + engine brake + ABS brake)
    const float speed01{std::clamp(state_.speedKmh / std::max(config_.physics.topSpeedNormalKmh, 1.0f), 0.0f, 1.0f)};
    float fxLongFront{0.0f};
    float fxLongRear{0.0f};
    float fxAero{0.0f};
    float fxRoll{0.0f};
    float fyFront{0.0f};
    float fyRear{0.0f};
    float yawAssist{0.0f};

    if (!state_.isAirborne) {
        const int32_t gearIdx{std::clamp(state_.gear - 1, 0, 5)};
        const float gearRatio{config_.physics.gearRatios[static_cast<size_t>(gearIdx)]};
        const float totalRatio{gearRatio * config_.physics.finalDriveRatio};
        const float effThrottle{
            std::max(throttle, (state_.boostActive || state_.boostPadTimer > 0.0f) ? 1.0f : 0.0f)};
        const float clutchFactor{(shiftCutTimer_ > 0.0f) ? 0.18f : 1.0f};

        // Simcade GT3 DCT/electric-assist torque gain keeps brisk 0-120 km/h while preserving mass/gear/torque ratios
        const float powertrainGain{std::clamp(config_.physics.baseAccelMs2 / 7.2f, 1.0f, 3.2f)};
        float boostTorqueMult{1.0f};
        if (state_.isOverdrive) {
            boostTorqueMult = 1.58f;
        } else if (state_.boostActive || state_.boostPadTimer > 0.0f) {
            boostTorqueMult = 1.44f;
        }
        boostTorqueMult += 0.18f * slipstreamStrength_;

        float fxEngine{0.0f};
        if (state_.isReversing) {
            constexpr float kMaxRevMs{38.0f * kKmhToMs};
            if (brake > 0.05f && vForward_ > -kMaxRevMs) {
                fxEngine = -m * 11.5f * brake;
            }
            if (throttle > 0.15f) {
                fxEngine = m * 18.0f;
            }
        } else {
            const float rawWheelForce{
                (EvaluateTorqueNm(state_.rpm01, config_.physics.peakEngineTorqueNm) * powertrainGain * totalRatio *
                 0.90f / wheelRadius) *
                effThrottle * boostTorqueMult * clutchFactor};
            const float limiter{std::clamp(1.0f - (state_.speedKmh - targetTopKmh) / 6.0f, 0.0f, 1.0f)};
            fxEngine = rawWheelForce * limiter;

            // Engine braking when off-throttle
            if (effThrottle < 0.05f && vForward_ > 0.5f) {
                fxEngine -= (150.0f + 460.0f * state_.rpm01) * (gearRatio / 3.45f);
            }
        }

        // ABS + EBD-limited front/rear braking distribution (optional via absEnabled)
        float fxBrakeFront{0.0f};
        float fxBrakeRear{0.0f};
        if (!state_.isReversing && brake > 0.01f && vForward_ > 0.1f) {
            const float totalBrake{config_.physics.brakeDecelMs2 * m * brake};
            const float biasF{std::clamp(config_.physics.brakeBiasFront, 0.3f, 0.85f)};
            if (config_.physics.absEnabled) {
                fxBrakeFront = -std::min(totalBrake * biasF, 0.86f * muMean * fzFrontAxle);
                fxBrakeRear = -std::min(totalBrake * (1.0f - biasF), 0.68f * muMean * fzRearAxle);
            } else {
                fxBrakeFront = -std::min(totalBrake * biasF, 1.05f * muMean * fzFrontAxle);
                fxBrakeRear = -std::min(totalBrake * (1.0f - biasF), 1.00f * muMean * fzRearAxle);
            }
        }

        // Aero drag, rolling resistance, runoff gravel drag & gravity slope/banking
        const float vSign{(vForward_ >= 0.0f) ? 1.0f : -1.0f};
        fxAero = -0.5f * 1.225f * config_.physics.dragAreaCdA * vForward_ * std::abs(vForward_);
        fxRoll = -vSign * (0.015f * m * kG + (inRunoff ? (13.0f * m) : 0.0f));
        const float fSlopeLong{-m * kG * std::clamp(curSample.tangent.y, -0.45f, 0.45f)};
        const float fBankLat{-m * kG * std::clamp(curSample.right.y, -0.45f, 0.45f)};

        // Step D: Non-linear Pacejka-style lateral tire forces + Kamm friction circle
        const float lf{config_.physics.wheelbaseM * (1.0f - config_.physics.frontWeightBias)};
        const float lr{config_.physics.wheelbaseM * config_.physics.frontWeightBias};
        const float maxSteerRad{glm::mix(glm::radians(28.0f), glm::radians(11.5f), speed01)};
        const float deltaF{state_.isReversing ? (-steer * maxSteerRad) : (steer * maxSteerRad)};
        const float vLongSafe{std::max(std::abs(vForward_), 2.5f)};
        const float alphaF{std::atan2(vLateral_ + lf * yawRate_, vLongSafe) - deltaF};
        const float alphaR{std::atan2(vLateral_ - lr * yawRate_, vLongSafe)};

        float muFront{muMean};
        float muRear{muMean};
        if (state_.driftState == DriftState::DriftInitiation) {
            muRear *= 0.72f;
        } else if (state_.driftState == DriftState::ActiveDrift) {
            muRear *= 0.78f;
        }

        auto evalLatForce = [](float alphaRad, float fz, float mu, float cornerStiff,
                               float peakAlphaRad) noexcept -> float {
            (void)cornerStiff;
            const float fyMax{mu * fz};
            const float s{alphaRad / std::max(peakAlphaRad, 0.05f)};
            // Smooth Pacejka Magic Formula approximation (B=1.85, C=1.40) with full near-zero cornering stiffness
            return -fyMax * std::sin(1.40f * std::atan(1.85f * s));
        };

        const float cornerStiff{config_.physics.corneringStiffnessNPerRad};
        const float peakAlphaF{glm::radians(8.5f)};
        const float peakAlphaR{glm::radians(10.0f)};
        fyFront = evalLatForce(alphaF, fzFrontAxle, muFront, cornerStiff, peakAlphaF);
        fyRear = evalLatForce(alphaR, fzRearAxle, muRear, cornerStiff, peakAlphaR);

        // AWD Simcade drive split (50/50 in NormalGrip for planted traction, rear-biased 30/70 in Drift)
        const bool isDrifting{(state_.driftState == DriftState::DriftInitiation ||
                               state_.driftState == DriftState::ActiveDrift)};
        const float frontDriveShare{isDrifting ? 0.30f : 0.50f};
        const float driveF{fxEngine * frontDriveShare};
        const float driveR{fxEngine * (1.0f - frontDriveShare)};
        fxLongFront = driveF + fxBrakeFront;
        fxLongRear = driveR + fxBrakeRear;

        // Kamm circle with TCS: in NormalGrip prioritize lateral stability (trim excess drive torque before lateral grip)
        const float latRatioF{std::abs(fyFront) / std::max(muFront * fzFrontAxle, 1.0f)};
        const float latRatioR{std::abs(fyRear) / std::max(muRear * fzRearAxle, 1.0f)};
        const float longFactorF{glm::mix(1.55f, 1.05f, std::clamp(latRatioF, 0.0f, 1.0f))};
        const float longFactorR{glm::mix(1.55f, 1.05f, std::clamp(latRatioR, 0.0f, 1.0f))};
        const float fMaxFront{std::max(1.0f, muFront * longFactorF * fzFrontAxle)};
        const float fMaxRear{std::max(1.0f, muRear * longFactorR * fzRearAxle)};
        if (!isDrifting && config_.physics.tcsEnabled) {
            if (fxLongFront > 0.0f) {
                const float availF{std::sqrt(std::max(0.0f, fMaxFront * fMaxFront - fyFront * fyFront))};
                fxLongFront = std::min(fxLongFront, availF);
            }
            if (fxLongRear > 0.0f) {
                const float availR{std::sqrt(std::max(0.0f, fMaxRear * fMaxRear - fyRear * fyRear))};
                fxLongRear = std::min(fxLongRear, availR);
            }
        }
        const float magF{std::hypot(fxLongFront, fyFront)};
        if (magF > fMaxFront) {
            const float sc{fMaxFront / magF};
            fxLongFront *= sc;
            fyFront *= sc;
        }
        const float magR{std::hypot(fxLongRear, fyRear)};
        if (magR > fMaxRear) {
            const float sc{fMaxRear / magR};
            fxLongRear *= sc;
            fyRear *= sc;
        }

        // Track wheel slip ratios for VFX / telemetry (FL, FR, RL, RR)
        const float slipF{std::clamp(std::abs(alphaF) / glm::radians(18.0f) + std::abs(fxBrakeFront) / fMaxFront, 0.0f, 1.5f)};
        const float slipR{std::clamp(std::abs(alphaR) / glm::radians(18.0f) + std::abs(fxLongRear) / fMaxRear * 0.6f, 0.0f, 1.5f)};
        state_.wheelSlipRatio = {slipF, slipF, slipR, slipR};

        // Simcade Drift Bridge (keeps ArcadeCarTest contracts 100% crisp and keyboard-friendly)
        float betaRad{std::atan2(-vLateral_, vLongSafe)};
        if (state_.driftState == DriftState::DriftInitiation) {
            const float dirF{static_cast<float>(state_.driftDir)};
            const float angleHeadroom{std::clamp(1.0f - std::abs(betaRad) / std::max(maxBetaRad, 0.1f), 0.0f, 1.0f)};
            yawAssist = dirF * 2400.0f * angleHeadroom + dirF * 2200.0f;
            // Help build initial lateral slide smoothly during the 0.11 s initiation window
            const float targetBeta{dirF * glm::radians(config_.drift.minAngleDeg * 0.92f)};
            const float blendedBeta{ExpSmooth(betaRad, targetBeta, 10.0f, safeDt)};
            vLateral_ = -std::tan(std::clamp(blendedBeta, -maxBetaRad, maxBetaRad)) * vLongSafe;
        } else if (state_.driftState == DriftState::ActiveDrift) {
            state_.driftTimer += safeDt;
            const float dirF{static_cast<float>(state_.driftDir)};
            const float signedSteer{steer * dirF};
            const float targetBetaMag{
                glm::mix(glm::radians(16.0f), maxBetaRad * 0.95f, std::clamp(signedSteer * 0.5f + 0.5f, 0.0f, 1.0f))};
            const float targetBeta{dirF * targetBetaMag};
            betaRad = std::clamp(ExpSmooth(betaRad, targetBeta, 8.5f, safeDt), -maxBetaRad, maxBetaRad);
            vLateral_ = -std::tan(betaRad) * vLongSafe;

            const float curvYaw{vLongSafe * curSample.curvature};
            if (signedSteer < 0.0f) {
                // Countersteer stabilization damps yawRate smoothly toward track curvature
                yawRate_ = ExpSmooth(yawRate_, curvYaw, 9.0f, safeDt);
            } else {
                yawAssist = dirF * (1200.0f + 1600.0f * std::clamp(signedSteer, 0.0f, 1.0f));
            }

            const float angleFactor{std::clamp(std::abs(betaRad) / std::max(maxBetaRad, 0.1f), 0.3f, 1.0f)};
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

            const bool straightened{!input.driftHeld && signedSteer < -0.55f && state_.driftTimer > 0.25f};
            const bool releasedNeutral{!input.driftHeld && std::abs(steer) < 0.08f && state_.driftTimer > 0.30f};
            if (state_.speedKmh < config_.drift.abortSpeedKmh) {
                bankDrift(false);
            } else if (straightened || releasedNeutral) {
                bankDrift(true);
            }
        } else if (state_.driftState == DriftState::NormalGrip || state_.driftState == DriftState::DriftExitBoost) {
            // ESC yaw stability in NormalGrip prevents unintended spinouts while preserving responsive turn-in
            if (config_.physics.driftAssistEnabled) {
                const float betaErr{betaRad};
                yawAssist = -yawRate_ * 950.0f - betaErr * 6800.0f;
                if (std::abs(betaRad) > glm::radians(8.5f) && vForward_ > 6.0f) {
                    vLateral_ *= std::exp(-11.0f * safeDt);
                    yawRate_ *= std::exp(-6.5f * safeDt);
                }
            }
        }

        // Semi-implicit Euler integration (120 Hz)
        const float fxTotal{fxLongFront + fxLongRear + fxAero + fxRoll + fSlopeLong - puddleDragL - puddleDragR};
        const float fyTotal{fyFront + fyRear + fBankLat};
        const float tauYaw{lf * fyFront - lr * fyRear +
                           (puddleDragR - puddleDragL) * (config_.physics.trackWidthM * 0.5f) + yawAssist};

        const float axBody{fxTotal / m + vLateral_ * yawRate_};
        const float ayBody{fyTotal / m - vForward_ * yawRate_};
        vForward_ += axBody * safeDt;
        vLateral_ += ayBody * safeDt;
        yawRate_ += (tauYaw / std::max(config_.physics.yawInertiaKgM2, 200.0f)) * safeDt;

        // Clamp against NaN or runaway reverse/forward velocity
        if (!std::isfinite(vForward_) || !std::isfinite(vLateral_) || !std::isfinite(yawRate_)) {
            vForward_ = 0.0f;
            vLateral_ = 0.0f;
            yawRate_ = 0.0f;
        }
        vForward_ = std::clamp(vForward_, -38.0f * kKmhToMs, (config_.physics.topSpeedBoostKmh + 44.0f) * kKmhToMs);
        yawRate_ = std::clamp(yawRate_, -2.8f, 2.8f);

        // Enforce slip-angle clamp inside Drift states
        if (state_.driftState == DriftState::ActiveDrift || state_.driftState == DriftState::DriftInitiation) {
            const float vSafePost{std::max(std::abs(vForward_), 2.5f)};
            const float curBeta{std::atan2(-vLateral_, vSafePost)};
            if (std::abs(curBeta) > maxBetaRad) {
                vLateral_ = -std::tan(std::clamp(curBeta, -maxBetaRad, maxBetaRad)) * vSafePost;
                yawRate_ *= 0.72f;
            }
        }

        // Anti-jitter dead-stop clamp below 0.4 m/s
        if (std::abs(vForward_) < 0.4f && throttle < 0.05f && !state_.isReversing) {
            vForward_ = 0.0f;
            vLateral_ *= std::exp(-25.0f * safeDt);
            yawRate_ *= std::exp(-25.0f * safeDt);
        }

        filteredAx_ = ExpSmooth(filteredAx_, axBody, 45.0f, safeDt);
        filteredAy_ = ExpSmooth(filteredAy_, ayBody, 45.0f, safeDt);
        state_.longitudinalG = filteredAx_ / kG;
        state_.lateralG = filteredAy_ / kG;
        state_.airPitchRad = ExpSmooth(state_.airPitchRad, 0.0f, 14.0f, safeDt);
    } else {
        // Airborne: gentle air drag & mid-air nose pitch authority (+-6 deg)
        const float fxAir{-0.5f * 1.225f * config_.physics.dragAreaCdA * vForward_ * std::abs(vForward_)};
        vForward_ += (fxAir / m) * safeDt;
        yawRate_ = ExpSmooth(yawRate_, steer * 0.25f, 6.0f, safeDt);
        const float targetAirPitch{glm::radians((brake - throttle) * 6.0f)};
        state_.airPitchRad = ExpSmooth(state_.airPitchRad, targetAirPitch, 7.0f, safeDt);
        state_.wheelSlipRatio = {0.0f, 0.0f, 0.0f, 0.0f};
        filteredAx_ = ExpSmooth(filteredAx_, fxAir / m, 20.0f, safeDt);
        filteredAy_ = ExpSmooth(filteredAy_, 0.0f, 20.0f, safeDt);
        state_.longitudinalG = filteredAx_ / kG;
        state_.lateralG = filteredAy_ / kG;
    }

    state_.yawRad = WrapAnglePi(state_.yawRad + yawRate_ * safeDt);
    const glm::vec3 fwdW{ForwardXZ(state_.yawRad)};
    const glm::vec3 rightW{RightXZ(state_.yawRad)};
    const glm::vec3 velW{fwdW * vForward_ + rightW * vLateral_};
    state_.speedMs = std::min(glm::length(velW), (config_.physics.topSpeedBoostKmh + 44.0f) * kKmhToMs);
    state_.speedKmh = state_.speedMs * kMsToKmh;
    state_.vForwardMs = vForward_;
    state_.vLateralMs = vLateral_;
    state_.yawRateRadSec = yawRate_;
    if (state_.speedMs > 0.25f) {
        state_.velAngleRad = state_.isReversing ? std::atan2(-velW.x, velW.z) : std::atan2(velW.x, -velW.z);
    } else {
        state_.velAngleRad = state_.yawRad;
    }
    state_.slipAngleDeg =
        glm::degrees(std::clamp(WrapAnglePi(state_.yawRad - state_.velAngleRad), -maxBetaRad, maxBetaRad));

    // Advance XZ position along world velocity vector
    const float prevS{state_.s};
    state_.worldPos.x += velW.x * safeDt;
    state_.worldPos.z += velW.z * safeDt;

    // Project onto TrackSpline
    const TrackProjection proj{track.ProjectPoint(state_.worldPos, prevS)};
    state_.s = proj.s;
    state_.d = proj.d;
    state_.trackGroundY = proj.trackY;

    // Vertical & Airborne physics over crests/jumps (use centerline pos.y so lateral banking slide never triggers false jumps)
    const float rawSlopeVel{(proj.sample.pos.y - prevTrackY_) / safeDt};
    const float groundSlopeVel{std::clamp(rawSlopeVel, -40.0f, 40.0f)};
    prevTrackY_ = proj.sample.pos.y;

    if (!state_.isAirborne) {
        // Launch into air when cresting a sharp downward drop at high speed (m/s^2 curvature acceleration)
        const float dropAccel{(prevGroundSlopeVel_ - groundSlopeVel) / safeDt};
        if (state_.speedKmh > 135.0f && dropAccel > 8.5f && groundSlopeVel < -0.5f) {
            state_.isAirborne = true;
            state_.verticalVel = std::max(prevGroundSlopeVel_, 2.0f);
            state_.airTimeSec = 0.0f;
            for (auto& ws : wheelSprings_) {
                ws.value = std::min(ws.value, 0.0f);
                ws.velocity = std::min(ws.velocity, -0.8f);
            }
            if (state_.driftState == DriftState::ActiveDrift) {
                bankDrift(false);
            }
            state_.driftState = DriftState::Airborne;
        } else {
            state_.carY = state_.trackGroundY;
            state_.verticalVel = groundSlopeVel;
        }
    }

    if (state_.isAirborne) {
        state_.verticalVel -= 22.0f * safeDt;
        state_.carY += state_.verticalVel * safeDt;
        state_.airTimeSec += safeDt;
        if (state_.carY <= state_.trackGroundY) {
            state_.carY = state_.trackGroundY;
            const float landedAirTime{state_.airTimeSec};
            const float impactVy{std::abs(state_.verticalVel)};
            state_.verticalVel = 0.0f;
            state_.isAirborne = false;
            state_.airTimeSec = 0.0f;
            state_.driftState = DriftState::NormalGrip;
            landingReboundTimer_ = 0.22f;
            if (impactVy > 8.0f) {
                const float lossFrac{std::clamp((impactVy - 8.0f) * 0.015f, 0.0f, 0.07f)};
                state_.speedMs *= (1.0f - lossFrac);
                state_.speedKmh = state_.speedMs * kMsToKmh;
            }
            const int32_t airPts{static_cast<int32_t>(std::lround(landedAirTime * 600.0f))};
            if (landedAirTime >= 0.25f && airPts > 0) {
                state_.totalDriftPts += airPts;
                state_.boostPercent = std::min(100.0f, state_.boostPercent + std::min(15.0f, landedAirTime * 12.0f));
                outEvents.push_back(SimEvent{
                    .type = SimEventType::AirborneLand,
                    .value0 = landedAirTime,
                    .value1 = static_cast<float>(airPts),
                    .intVal = airPts,
                });
            }
        }
    }
    prevGroundSlopeVel_ = groundSlopeVel;

    const float projHalfRoad{proj.sample.width * 0.5f};
    const float maxD{std::max(1.0f, projHalfRoad + proj.sample.runoffWidthM - config_.physics.carHalfWidthM)};
    const float distToWall{std::max(0.0f, maxD - std::abs(state_.d))};
    state_.closeToWall = (distToWall < config_.boost.closeWallDistM);
    state_.onCurb = !state_.isAirborne && ((state_.d < -(projHalfRoad - 2.2f) && proj.sample.curbLeft) ||
                                           (state_.d > (projHalfRoad - 2.2f) && proj.sample.curbRight));

    // Apex-Mastery: clip inside curb of sharp corner at > 125 km/h
    if (state_.onCurb && std::abs(proj.sample.curvature) > 0.015f && state_.speedKmh > 125.0f &&
        apexCooldown_ <= 0.0f) {
        apexCooldown_ = 1.6f;
        state_.totalDriftPts += 200;
        ++state_.apexCount;
        RefreshDriftComboWindow();
        outEvents.push_back(SimEvent{.type = SimEventType::ApexHit, .value0 = 200.0f});
    }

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

    const float boostPadMinMs{(config_.physics.topSpeedNormalKmh + 25.0f) * kKmhToMs};
    const int32_t padId{track.CheckBoostPad(prevS, state_.s, state_.d)};
    if (padId >= 0 && padId != state_.lastBoostPadId && !state_.isAirborne) {
        state_.lastBoostPadId = padId;
        state_.boostPercent = std::min(100.0f, state_.boostPercent + config_.boost.padChargePercent);
        state_.boostPadTimer = 0.8f;
        vForward_ = std::max(vForward_, boostPadMinMs);
        state_.speedMs = std::hypot(vForward_, vLateral_);
        state_.speedKmh = state_.speedMs * kMsToKmh;
        state_.vForwardMs = vForward_;
        outEvents.push_back(SimEvent{.type = SimEventType::BoostPad, .value0 = state_.boostPercent, .intVal = padId});
    } else if (padId < 0) {
        state_.lastBoostPadId = -1;
    }

    // Step E: Impulse wall collision & WallSlide resolution
    state_.inWallSlide = false;
    state_.wallHitAngleDeg = 0.0f;
    if (std::abs(state_.d) > maxD) {
        const float wallSign{(state_.d > 0.0f) ? 1.0f : -1.0f};
        state_.d = wallSign * maxD;
        state_.worldPos.x = proj.sample.pos.x + proj.sample.right.x * state_.d;
        state_.worldPos.z = proj.sample.pos.z + proj.sample.right.z * state_.d;
        state_.trackGroundY = proj.sample.pos.y + proj.sample.right.y * state_.d;
        if (!state_.isAirborne) {
            state_.carY = state_.trackGroundY;
        }

        const float tangentYaw{YawFromDirXZ(proj.sample.tangent)};
        const float hitAngleRad{std::abs(WrapAnglePi(state_.velAngleRad - tangentYaw))};
        const float hitAngleDeg{glm::degrees(hitAngleRad)};
        state_.wallHitAngleDeg = hitAngleDeg;
        state_.inWallSlide = true;

        const glm::vec3 wallNormalOut{proj.sample.right * wallSign};
        const float vDotN{glm::dot(velW, wallNormalOut)};
        glm::vec3 velRefl{velW};
        if (vDotN > 0.0f) {
            constexpr float kWallRestitution{0.24f};
            velRefl = velW - (1.0f + kWallRestitution) * vDotN * wallNormalOut;
            const float damp{std::clamp(1.0f - 0.18f * (vDotN / std::max(state_.speedMs, 1.0f)), 0.65f, 1.0f)};
            velRefl *= damp;
        }
        vForward_ = glm::dot(velRefl, fwdW);
        vLateral_ = glm::dot(velRefl, rightW);
        // Smoothly steer yaw back toward wall tangent WITHOUT accumulating runaway yawRate every tick
        const float yawErrWall{WrapAnglePi(tangentYaw - state_.yawRad)};
        state_.yawRad = WrapAnglePi(state_.yawRad + yawErrWall * (1.0f - std::exp(-6.0f * safeDt)));
        yawRate_ = ExpSmooth(yawRate_, yawErrWall * 1.2f, 16.0f, safeDt);
        yawRate_ = std::clamp(yawRate_, -2.2f, 2.2f);

        if (hitAngleDeg > config_.wallSlide.softImpactMaxDeg && wallImpactCooldown_ <= 0.0f &&
            state_.speedKmh > 30.0f) {
            vForward_ *= config_.wallSlide.hardImpactSpeedMult;
            vLateral_ *= config_.wallSlide.hardImpactSpeedMult;
            wallImpactCooldown_ = 0.25f;
            if (state_.driftState == DriftState::ActiveDrift || state_.pendingDriftPts > 0.0f || state_.comboMult > 1) {
                state_.pendingDriftPts = 0.0f;
                state_.comboMult = 1;
                outEvents.push_back(SimEvent{.type = SimEventType::ComboLost, .value0 = hitAngleDeg});
            }
            state_.driftState = DriftState::WallSlide;
            state_.driftDir = 0;
            state_.yawRad = WrapAnglePi(state_.yawRad + yawErrWall * 0.45f);
            yawRate_ *= 0.35f;
            outEvents.push_back(
                SimEvent{.type = SimEventType::WallHardImpact, .value0 = hitAngleDeg, .value1 = state_.speedKmh});
        } else {
            const float scrapeKeep{std::max(0.0f, 1.0f - config_.wallSlide.softSpeedLossPerSec * safeDt)};
            vForward_ *= scrapeKeep;
            vLateral_ *= scrapeKeep;
            if (state_.speedKmh > 25.0f) {
                outEvents.push_back(
                    SimEvent{.type = SimEventType::WallSoftScrape, .value0 = hitAngleDeg, .value1 = state_.speedKmh});
            }
        }
        state_.speedMs = std::hypot(vForward_, vLateral_);
        state_.speedKmh = state_.speedMs * kMsToKmh;
        state_.vForwardMs = vForward_;
        state_.vLateralMs = vLateral_;
        state_.yawRateRadSec = yawRate_;
        if (state_.speedMs > 0.25f) {
            state_.velAngleRad = state_.isReversing ? std::atan2(-velRefl.x, velRefl.z) : std::atan2(velRefl.x, -velRefl.z);
        }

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
