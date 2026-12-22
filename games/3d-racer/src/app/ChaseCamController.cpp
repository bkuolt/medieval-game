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

} // namespace

void ChaseCamController::Reset(const sim::ArcadeCarState& car, const sim::TrackSpline& track) noexcept {
    const sim::TrackSample sample{track.EvaluateAtS(car.s)};
    const float tangentYaw{YawFromDirXZ(sample.tangent)};
    camYawRad_ = BlendAngles(tangentYaw, car.velAngleRad, 0.70f);
    smoothCamY_ = car.worldPos.y + 2.15f;
    smoothLatSwing_ = 0.0f;
    smoothRollRad_ = 0.0f;
    boostBlend_ = 0.0f;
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
    const float tangentYaw{YawFromDirXZ(sample.tangent)};
    const float desiredYaw{BlendAngles(tangentYaw, car.velAngleRad, 0.72f)};

    if (session.phase == sim::RacePhase::Finished) {
        finishOrbitOffset_ += 0.35f * safeDt;
    } else {
        finishOrbitOffset_ = 0.0f;
    }

    const float yawAlpha{1.0f - std::exp(-7.8f * safeDt)};
    camYawRad_ = BlendAngles(camYawRad_, desiredYaw, yawAlpha);

    const float effYaw{lookBack ? sim::ArcadeCar::WrapAnglePi(camYawRad_ + glm::pi<float>())
                                : sim::ArcadeCar::WrapAnglePi(camYawRad_ + finishOrbitOffset_)};
    const glm::vec3 camFwd{sim::ArcadeCar::ForwardXZ(effYaw)};
    const glm::vec3 camRight{sim::ArcadeCar::RightXZ(effYaw)};
    const glm::vec3 carFwd{sim::ArcadeCar::ForwardXZ(car.yawRad)};

    const float betaCam{sim::ArcadeCar::WrapAnglePi(car.yawRad - camYawRad_)};
    const float targetSwing{lookBack ? 0.0f : std::clamp(-betaCam * 1.45f, -1.35f, 1.35f)};
    smoothLatSwing_ += (targetSwing - smoothLatSwing_) * (1.0f - std::exp(-6.5f * safeDt));

    glm::vec3 eye{0.0f};
    glm::vec3 target{0.0f};

    const float distMult{(mode_ == CameraViewMode::ChaseFar) ? 1.28f : 1.0f};
    const float heightMult{(mode_ == CameraViewMode::ChaseFar) ? 1.22f : 1.0f};
    const float targetY{car.worldPos.y + cfg.chaseHeightM * heightMult};
    smoothCamY_ += (targetY - smoothCamY_) * (1.0f - std::exp(-9.5f * safeDt));

    if (session.phase == sim::RacePhase::Countdown && !lookBack && mode_ != CameraViewMode::HoodCam &&
        mode_ != CameraViewMode::BumperCam) {
        // Cinematic low-angle front-3/4 flyby (2.7 s -> 0.0 s) swinging behind car on GO!
        const float u{std::clamp(1.0f - session.countdownTimer / 2.7f, 0.0f, 1.0f)};
        const float s{u * u * (3.0f - 2.0f * u)};
        const glm::vec3 cRight{sim::ArcadeCar::RightXZ(car.yawRad)};
        const glm::vec3 introEye{car.worldPos + carFwd * 5.2f + cRight * 3.8f + glm::vec3{0.0f, 1.48f, 0.0f}};
        const glm::vec3 introTarget{car.worldPos + carFwd * 0.4f + glm::vec3{0.0f, 0.78f, 0.0f}};
        const glm::vec3 chaseEye{car.worldPos - camFwd * (cfg.chaseDistM * distMult) +
                                 glm::vec3{0.0f, cfg.chaseHeightM * heightMult, 0.0f}};
        const glm::vec3 chaseTarget{car.worldPos + camFwd * cfg.lookAheadM + glm::vec3{0.0f, cfg.lookHeightM, 0.0f}};
        eye = glm::mix(introEye, chaseEye, s * s);
        target = glm::mix(introTarget, chaseTarget, s * s);
        eye.y = std::max(eye.y, std::max(car.trackGroundY, floorSurfaceY) + 0.72f);
    } else if (mode_ == CameraViewMode::HoodCam && !lookBack && session.phase != sim::RacePhase::Finished) {
        eye = car.worldPos + carFwd * 0.45f + glm::vec3{0.0f, 1.24f, 0.0f};
        target = eye + carFwd * 24.0f + glm::vec3{0.0f, -0.35f, 0.0f};
    } else if (mode_ == CameraViewMode::BumperCam && !lookBack && session.phase != sim::RacePhase::Finished) {
        eye = car.worldPos + carFwd * 2.15f + glm::vec3{0.0f, 0.62f, 0.0f};
        target = eye + carFwd * 26.0f + glm::vec3{0.0f, -0.15f, 0.0f};
    } else {
        eye = car.worldPos - camFwd * (cfg.chaseDistM * distMult) + camRight * smoothLatSwing_;
        eye.y = smoothCamY_;
        const float minFloorY{std::max(car.trackGroundY, floorSurfaceY) + 0.85f};
        eye.y = std::max(eye.y, minFloorY);

        target = car.worldPos + camFwd * cfg.lookAheadM + glm::vec3{0.0f, cfg.lookHeightM, 0.0f};
        if (lookBack) {
            target = car.worldPos + camFwd * 4.5f + glm::vec3{0.0f, cfg.lookHeightM, 0.0f};
        }
    }

    // Trauma^2 camera shake
    if (trauma_ > 0.001f) {
        shakePhase_ += safeDt * 42.0f;
        const float amp{trauma_ * trauma_ * 0.22f};
        const glm::vec3 shakeOffset{camRight * (std::sin(shakePhase_) * amp) +
                                    glm::vec3{0.0f, std::cos(shakePhase_ * 1.37f) * amp * 0.7f, 0.0f}};
        eye += shakeOffset;
        target += shakeOffset * 0.45f;
    }

    const float boostTarget{(car.boostActive || car.exitBoostTimer > 0.0f || car.boostPadTimer > 0.0f) ? 1.0f : 0.0f};
    boostBlend_ += (boostTarget - boostBlend_) * (1.0f - std::exp(-8.0f * safeDt));

    const float speed01{std::clamp(car.speedKmh / 235.0f, 0.0f, 1.0f)};
    const float fovDeg{cfg.fovBaseDeg + cfg.fovTopSpeedAddDeg * speed01 + cfg.fovBoostAddDeg * boostBlend_ +
                       car.slipstreamStrength * 3.5f};

    // Banking roll + drift roll
    const float trackBankRad{std::asin(std::clamp(glm::dot(sample.right, glm::vec3{0.0f, 1.0f, 0.0f}), -0.35f, 0.35f))};
    const float maxRollRad{glm::radians(cfg.maxRollDeg + 2.5f)};
    const float targetRoll{
        lookBack ? 0.0f : std::clamp(-betaCam * 0.065f + trackBankRad * 0.45f, -maxRollRad, maxRollRad)};
    smoothRollRad_ += (targetRoll - smoothRollRad_) * (1.0f - std::exp(-8.5f * safeDt));

    camera.SetMode(bgl::core::CameraMode::Fly);
    camera.SetPositionAndTarget(eye, target);
    camera.SetFieldOfView(glm::radians(fovDeg));
    camera.SetRoll(smoothRollRad_);
}

} // namespace racer::app
