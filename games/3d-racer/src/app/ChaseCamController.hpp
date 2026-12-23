/**
 * @file ChaseCamController.hpp
 * @brief Multi-mode arcade camera (ChaseStandard, ChaseFar, HoodCam, BumperCam) with drift lateral swing,
 *        vertical damper, track banking roll, terrain clamp, speed/boost FOV, trauma shake, and finish orbit.
 */
#ifndef RACER_APP_CHASECAMCONTROLLER_HPP
#define RACER_APP_CHASECAMCONTROLLER_HPP

#include "core/Camera.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <cstdint>
#include <span>

namespace racer::app {

enum class CameraViewMode : uint8_t {
    ChaseStandard = 0,
    ChaseFar,
    HoodCam,
    CockpitCam,
    BumperCam,
};

class ChaseCamController {
public:
    void Reset(const sim::ArcadeCarState& car, const sim::TrackSpline& track) noexcept;

    void CycleMode() noexcept {
        mode_ = static_cast<CameraViewMode>((static_cast<uint8_t>(mode_) + 1u) % 5u);
    }
    [[nodiscard]] CameraViewMode GetMode() const noexcept { return mode_; }
    [[nodiscard]] const char* GetModeName() const noexcept {
        switch (mode_) {
        case CameraViewMode::ChaseStandard:
            return "CHASE";
        case CameraViewMode::ChaseFar:
            return "CHASE FAR";
        case CameraViewMode::HoodCam:
            return "HOOD";
        case CameraViewMode::CockpitCam:
            return "COCKPIT";
        case CameraViewMode::BumperCam:
            return "BUMPER";
        }
        return "CHASE";
    }

    void Update(bgl::core::Camera& camera, const sim::CarCameraConfig& cfg, const sim::ArcadeCarState& car,
                const sim::RaceSessionState& session, const sim::TrackSpline& track,
                std::span<const sim::SimEvent> events, float dt, bool lookBack, float floorSurfaceY) noexcept;

private:
    CameraViewMode mode_{CameraViewMode::ChaseStandard};
    glm::vec3 camPos_{0.0f};
    glm::vec3 camPosVel_{0.0f};
    glm::vec3 camLookAt_{0.0f};
    glm::vec3 camLookVel_{0.0f};
    float camYawRad_{0.0f};
    float camYawVel_{0.0f};
    float smoothLatSwing_{0.0f};
    float smoothLatVel_{0.0f};
    float smoothRollRad_{0.0f};
    float rollVel_{0.0f};
    float fovDeg_{60.0f};
    float fovVel_{0.0f};
    float boostBlend_{0.0f};
    float boostVel_{0.0f};
    float longInertia_{0.0f};
    float longInertiaVel_{0.0f};
    float trauma_{0.0f};
    float shakePhase_{0.0f};
    float finishOrbitOffset_{0.0f};
    bool initialized_{false};
};

} // namespace racer::app

#endif // RACER_APP_CHASECAMCONTROLLER_HPP
