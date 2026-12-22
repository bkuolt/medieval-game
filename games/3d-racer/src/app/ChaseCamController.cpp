/**
 * @file ChaseCamController.cpp
 * @brief Arcade chase camera controller implementation.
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
        if (ev.type == sim::SimEventType::WallHardImpact) {
            trauma_ = std::min(1.0f, trauma_ + 0.55f);
        } else if (ev.type == sim::SimEventType::StartBoost || ev.type == sim::SimEventType::BoostIgnite) {
            trauma_ = std::min(1.0f, trauma_ + 0.25f);
        }
    }
    trauma_ = std::max(0.0f, trauma_ - 1.85f * safeDt);

    const sim::TrackSample sample{track.EvaluateAtS(car.s)};
    const float tangentYaw{YawFromDirXZ(sample.tangent)};
    const float desiredYaw{BlendAngles(tangentYaw, car.velAngleRad, 0.70f)};

    if (session.phase == sim::RacePhase::Finished) {
        finishOrbitOffset_ += 0.35f * safeDt;
    } else {
        finishOrbitOffset_ = 0.0f;
    }

    const float yawAlpha{1.0f - std::exp(-7.5f * safeDt)};
    camYawRad_ = BlendAngles(camYawRad_, desiredYaw, yawAlpha);

    const float effYaw{lookBack ? sim::ArcadeCar::WrapAnglePi(camYawRad_ + glm::pi<float>())
                                : sim::ArcadeCar::WrapAnglePi(camYawRad_ + finishOrbitOffset_)};
    const glm::vec3 camFwd{sim::ArcadeCar::ForwardXZ(effYaw)};
    const glm::vec3 camRight{sim::ArcadeCar::RightXZ(effYaw)};

    glm::vec3 eye{car.worldPos - camFwd * cfg.chaseDistM + glm::vec3{0.0f, cfg.chaseHeightM, 0.0f}};
    const float minFloorY{std::max(car.trackGroundY, floorSurfaceY) + 0.85f};
    eye.y = std::max(eye.y, minFloorY);

    glm::vec3 target{car.worldPos + camFwd * cfg.lookAheadM + glm::vec3{0.0f, cfg.lookHeightM, 0.0f}};
    if (lookBack) {
        target = car.worldPos + camFwd * 4.5f + glm::vec3{0.0f, cfg.lookHeightM, 0.0f};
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
    const float fovDeg{cfg.fovBaseDeg + cfg.fovTopSpeedAddDeg * speed01 + cfg.fovBoostAddDeg * boostBlend_};

    const float betaCam{sim::ArcadeCar::WrapAnglePi(car.yawRad - camYawRad_)};
    const float maxRollRad{glm::radians(cfg.maxRollDeg)};
    const float targetRoll{lookBack ? 0.0f : std::clamp(-betaCam * 0.06f, -maxRollRad, maxRollRad)};

    camera.SetMode(bgl::core::CameraMode::Fly);
    camera.SetPositionAndTarget(eye, target);
    camera.SetFieldOfView(glm::radians(fovDeg));
    camera.SetRoll(targetRoll);
}

} // namespace racer::app
