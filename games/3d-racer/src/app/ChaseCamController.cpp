/**
 * @file ChaseCamController.cpp
 * @brief Multi-mode arcade camera with drift lateral swing (-betaCam * 1.45), vertical damper, and banking roll.
 */
#include "app/ChaseCamController.hpp"
#include "sim/ArcadeCar.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace racer::app {

namespace {

[[nodiscard]] float YawFromDirXZ(const glm::vec3& d) noexcept {
    return std::atan2(d.x, -d.z);
}

[[nodiscard]] float BlendAngles(float a, float b, float t) noexcept {
    const float diff{sim::ArcadeCar::WrapAnglePi(b - a)};
    return sim::ArcadeCar::WrapAnglePi(a + diff * std::clamp(t, 0.0f, 1.0f));
}

[[nodiscard]] float SmoothDamp(float current, float target, float& currentVelocity, float smoothTime,
                               float dt) noexcept {
    const float st{std::max(0.0001f, smoothTime)};
    const float omega{2.0f / st};
    const float x{omega * dt};
    const float expFactor{1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x)};
    const float change{current - target};
    const float temp{(currentVelocity + omega * change) * dt};
    currentVelocity = (currentVelocity - omega * temp) * expFactor;
    return target + (change + temp) * expFactor;
}

[[nodiscard]] float SmoothDampAngle(float current, float target, float& currentVelocity, float smoothTime,
                                    float dt) noexcept {
    const float diff{sim::ArcadeCar::WrapAnglePi(target - current)};
    return sim::ArcadeCar::WrapAnglePi(SmoothDamp(current, current + diff, currentVelocity, smoothTime, dt));
}

[[nodiscard]] glm::vec3 SmoothDampVec3(const glm::vec3& current, const glm::vec3& target, glm::vec3& currentVelocity,
                                       float smoothTime, float dt) noexcept {
    return glm::vec3{
        SmoothDamp(current.x, target.x, currentVelocity.x, smoothTime, dt),
        SmoothDamp(current.y, target.y, currentVelocity.y, smoothTime, dt),
        SmoothDamp(current.z, target.z, currentVelocity.z, smoothTime, dt),
    };
}

} // namespace

void ChaseCamController::Reset(const sim::ArcadeCarState& car, const sim::TrackSpline& track) noexcept {
    const sim::TrackSample sample{track.EvaluateAtS(car.s)};
    const float tangentYaw{YawFromDirXZ(sample.tangent)};
    camYawRad_ = BlendAngles(tangentYaw, car.velAngleRad, 0.72f);
    const glm::vec3 camFwd{sim::ArcadeCar::ForwardXZ(camYawRad_)};
    camPos_ = car.worldPos - camFwd * 5.8f + glm::vec3{0.0f, 2.15f, 0.0f};
    camLookAt_ = car.worldPos + camFwd * 6.0f + glm::vec3{0.0f, 1.05f, 0.0f};
    camPosVel_ = glm::vec3{0.0f};
    camLookVel_ = glm::vec3{0.0f};
    camYawVel_ = 0.0f;
    smoothLatSwing_ = 0.0f;
    smoothLatVel_ = 0.0f;
    smoothRollRad_ = 0.0f;
    rollVel_ = 0.0f;
    fovDeg_ = 60.0f;
    fovVel_ = 0.0f;
    boostBlend_ = 0.0f;
    boostVel_ = 0.0f;
    longInertia_ = 0.0f;
    longInertiaVel_ = 0.0f;
    trauma_ = 0.0f;
    shakePhase_ = 0.0f;
    finishOrbitOffset_ = 0.0f;
    initialized_ = true;
}

void ChaseCamController::Update(bgl::core::Camera& camera, const sim::CarCameraConfig& cfg,
                                const sim::ArcadeCarState& car, const sim::RaceSessionState& session,
                                const sim::TrackSpline& track, std::span<const sim::SimEvent> events, float dt,
                                bool lookBack, float floorSurfaceY) noexcept {
    if (!initialized_) {
        Reset(car, track);
    }

    const float safeDt{std::clamp(dt, 0.0005f, 0.1f)};
    for (const auto& ev : events) {
        if (ev.type == sim::SimEventType::WallHardImpact || ev.type == sim::SimEventType::CarBump) {
            trauma_ = std::min(1.0f, trauma_ + 0.50f);
        } else if (ev.type == sim::SimEventType::AirborneLand) {
            trauma_ = std::min(1.0f, trauma_ + 0.35f);
        } else if (ev.type == sim::SimEventType::StartBoost || ev.type == sim::SimEventType::BoostIgnite) {
            trauma_ = std::min(1.0f, trauma_ + 0.24f);
        }
    }
    trauma_ = std::max(0.0f, trauma_ - 1.85f * safeDt);

    const sim::TrackSample sample{track.EvaluateAtS(car.s)};
    const float lookAheadDist{std::clamp(car.speedMs * 0.35f, 8.0f, 24.0f)};
    const sim::TrackSample aheadSample{track.EvaluateAtS(track.WrapS(car.s + lookAheadDist))};
    const float desiredYaw{BlendAngles(YawFromDirXZ(aheadSample.tangent), car.velAngleRad, 0.72f)};

    if (session.phase == sim::RacePhase::Finished) {
        finishOrbitOffset_ += 0.35f * safeDt;
    } else {
        finishOrbitOffset_ = 0.0f;
    }

    camYawRad_ = SmoothDampAngle(camYawRad_, desiredYaw, camYawVel_, 0.11f, safeDt);

    const float effYaw{lookBack ? sim::ArcadeCar::WrapAnglePi(camYawRad_ + glm::pi<float>())
                                : sim::ArcadeCar::WrapAnglePi(camYawRad_ + finishOrbitOffset_)};
    const glm::vec3 camFwd{sim::ArcadeCar::ForwardXZ(effYaw)};
    const glm::vec3 camRight{sim::ArcadeCar::RightXZ(effYaw)};
    const glm::vec3 carFwd{sim::ArcadeCar::ForwardXZ(car.yawRad)};

    const float betaCam{sim::ArcadeCar::WrapAnglePi(car.yawRad - camYawRad_)};
    const float targetSwing{lookBack ? 0.0f : std::clamp(-betaCam * 1.45f, -1.35f, 1.35f)};
    smoothLatSwing_ = SmoothDamp(smoothLatSwing_, targetSwing, smoothLatVel_, 0.14f, safeDt);

    const float targetLongInertia{lookBack ? 0.0f : std::clamp(-car.longitudinalG * 0.42f, -0.25f, 0.52f)};
    longInertia_ = SmoothDamp(longInertia_, targetLongInertia, longInertiaVel_, 0.12f, safeDt);

    glm::vec3 desiredEye{0.0f};
    glm::vec3 desiredTarget{0.0f};
    float posSmoothTime{0.065f};
    float lookSmoothTime{0.045f};

    const float distMult{(mode_ == CameraViewMode::ChaseFar) ? 1.28f : 1.0f};
    const float heightMult{(mode_ == CameraViewMode::ChaseFar) ? 1.22f : 1.0f};

    if (session.phase == sim::RacePhase::Countdown && !lookBack && mode_ != CameraViewMode::HoodCam &&
        mode_ != CameraViewMode::BumperCam) {
        // Cinematic low-angle front-3/4 flyby (2.7 s -> 0.0 s) swinging seamlessly behind car on GO!
        const float u{std::clamp(1.0f - session.countdownTimer / 2.7f, 0.0f, 1.0f)};
        const float s{u * u * (3.0f - 2.0f * u)};
        const glm::vec3 cRight{sim::ArcadeCar::RightXZ(car.yawRad)};
        const glm::vec3 introEye{car.worldPos + carFwd * 5.2f + cRight * 3.8f + glm::vec3{0.0f, 1.48f, 0.0f}};
        const glm::vec3 introTarget{car.worldPos + carFwd * 0.4f + glm::vec3{0.0f, 0.78f, 0.0f}};
        const glm::vec3 chaseEye{car.worldPos - camFwd * (cfg.chaseDistM * distMult) +
                                 glm::vec3{0.0f, cfg.chaseHeightM * heightMult, 0.0f}};
        const glm::vec3 chaseTarget{car.worldPos + camFwd * cfg.lookAheadM + glm::vec3{0.0f, cfg.lookHeightM, 0.0f}};
        desiredEye = glm::mix(introEye, chaseEye, s * s);
        desiredTarget = glm::mix(introTarget, chaseTarget, s * s);
        desiredEye.y = std::max(desiredEye.y, std::max(car.trackGroundY, floorSurfaceY) + 0.72f);

        if (session.countdownTimer <= 0.35f) {
            camPosVel_ = (desiredEye - camPos_) / safeDt;
            camLookVel_ = (desiredTarget - camLookAt_) / safeDt;
        } else {
            camPosVel_ = glm::vec3{0.0f};
            camLookVel_ = glm::vec3{0.0f};
        }
        camPos_ = desiredEye;
        camLookAt_ = desiredTarget;
    } else if (mode_ == CameraViewMode::HoodCam && !lookBack && session.phase != sim::RacePhase::Finished) {
        desiredEye = car.worldPos + carFwd * 0.45f + glm::vec3{0.0f, 1.24f, 0.0f};
        desiredTarget = desiredEye + carFwd * 24.0f + glm::vec3{0.0f, -0.35f, 0.0f};
        posSmoothTime = 0.005f;
        lookSmoothTime = 0.005f;
        camPos_ = SmoothDampVec3(camPos_, desiredEye, camPosVel_, posSmoothTime, safeDt);
        camLookAt_ = SmoothDampVec3(camLookAt_, desiredTarget, camLookVel_, lookSmoothTime, safeDt);
    } else if (mode_ == CameraViewMode::CockpitCam && !lookBack && session.phase != sim::RacePhase::Finished) {
        const glm::vec3 cRight{sim::ArcadeCar::RightXZ(car.yawRad)};
        desiredEye = car.worldPos - carFwd * 0.12f - cRight * 0.34f + glm::vec3{0.0f, 1.08f, 0.0f};
        desiredTarget = desiredEye + carFwd * 22.0f + glm::vec3{0.0f, -0.22f, 0.0f};
        posSmoothTime = 0.005f;
        lookSmoothTime = 0.005f;
        camPos_ = SmoothDampVec3(camPos_, desiredEye, camPosVel_, posSmoothTime, safeDt);
        camLookAt_ = SmoothDampVec3(camLookAt_, desiredTarget, camLookVel_, lookSmoothTime, safeDt);
    } else if (mode_ == CameraViewMode::BumperCam && !lookBack && session.phase != sim::RacePhase::Finished) {
        desiredEye = car.worldPos + carFwd * 2.15f + glm::vec3{0.0f, 0.62f, 0.0f};
        desiredTarget = desiredEye + carFwd * 26.0f + glm::vec3{0.0f, -0.15f, 0.0f};
        posSmoothTime = 0.005f;
        lookSmoothTime = 0.005f;
        camPos_ = SmoothDampVec3(camPos_, desiredEye, camPosVel_, posSmoothTime, safeDt);
        camLookAt_ = SmoothDampVec3(camLookAt_, desiredTarget, camLookVel_, lookSmoothTime, safeDt);
    } else {
        const float tunnelDistScale{car.inTunnel ? 0.80f : 1.0f};
        desiredEye =
            car.worldPos - camFwd * (cfg.chaseDistM * distMult * tunnelDistScale + longInertia_) + camRight * smoothLatSwing_;
        desiredEye.y = car.worldPos.y + cfg.chaseHeightM * heightMult * (car.inTunnel ? 0.84f : 1.0f);
        // C^1 smooth floor clamp eliminates hard popping on hills/dips
        const float minFloorY{std::max(car.trackGroundY, floorSurfaceY) + 0.85f};
        const float diff{desiredEye.y - minFloorY};
        desiredEye.y = 0.5f * (desiredEye.y + minFloorY + std::sqrt(diff * diff + 0.20f));
        // Tunnel ceiling camera clamp (Beta-13)
        if (car.inTunnel) {
            desiredEye.y = std::min(desiredEye.y, car.trackGroundY + 4.35f);
        }

        desiredTarget = car.worldPos + camFwd * (lookBack ? 4.5f : cfg.lookAheadM) +
                        glm::vec3{0.0f, cfg.lookHeightM, 0.0f};
        camPos_ = SmoothDampVec3(camPos_, desiredEye, camPosVel_, posSmoothTime, safeDt);
        camLookAt_ = SmoothDampVec3(camLookAt_, desiredTarget, camLookVel_, lookSmoothTime, safeDt);
    }

    glm::vec3 eye{camPos_};
    glm::vec3 target{camLookAt_};

    // 3-frequency trauma^2 vibration + subtle <= 3 mm high-speed buzz above 215 km/h
    const float highSpdBuzz{(car.speedKmh > 215.0f && session.phase == sim::RacePhase::Racing)
                                ? (0.003f * std::clamp((car.speedKmh - 215.0f) / 80.0f, 0.0f, 1.0f))
                                : 0.0f};
    if (trauma_ > 0.001f || highSpdBuzz > 0.0f) {
        shakePhase_ += safeDt * 1.4f;
        const float p{shakePhase_};
        const float nX{std::sin(p * 17.0f) * 0.5f + std::sin(p * 29.0f) * 0.32f + std::sin(p * 43.0f) * 0.18f};
        const float nY{std::cos(p * 19.0f) * 0.5f + std::cos(p * 31.0f) * 0.32f + std::cos(p * 47.0f) * 0.18f};
        const float amp{trauma_ * trauma_ * 0.22f + highSpdBuzz};
        const glm::vec3 shakeOffset{camRight * (nX * amp) + glm::vec3{0.0f, nY * amp * 0.7f, 0.0f}};
        eye += shakeOffset;
        target += shakeOffset * 0.45f;
    }

    const float boostTarget{(car.boostActive || car.exitBoostTimer > 0.0f || car.boostPadTimer > 0.0f) ? 1.0f : 0.0f};
    boostBlend_ = SmoothDamp(boostBlend_, boostTarget, boostVel_, 0.10f, safeDt);

    const float speed01{std::clamp(car.speedKmh / 235.0f, 0.0f, 1.0f)};
    const float targetFovDeg{cfg.fovBaseDeg + cfg.fovTopSpeedAddDeg * speed01 + cfg.fovBoostAddDeg * boostBlend_ +
                             car.slipstreamStrength * 3.5f};
    fovDeg_ = SmoothDamp(fovDeg_, targetFovDeg, fovVel_, 0.09f, safeDt);

    // Banking roll + drift roll
    const float trackBankRad{std::asin(std::clamp(glm::dot(sample.right, glm::vec3{0.0f, 1.0f, 0.0f}), -0.35f, 0.35f))};
    const float maxRollRad{glm::radians(cfg.maxRollDeg + 2.5f)};
    const float targetRoll{
        lookBack ? 0.0f : std::clamp(-betaCam * 0.065f + trackBankRad * 0.45f, -maxRollRad, maxRollRad)};
    smoothRollRad_ = SmoothDampAngle(smoothRollRad_, targetRoll, rollVel_, 0.11f, safeDt);

    camera.SetMode(bgl::core::CameraMode::Fly);
    camera.SetPositionAndTarget(eye, target);
    camera.SetFieldOfView(glm::radians(fovDeg_));
    camera.SetRoll(smoothRollRad_);
}

} // namespace racer::app
