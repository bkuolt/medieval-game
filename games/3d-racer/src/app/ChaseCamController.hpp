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
    BumperCam,
};

class ChaseCamController {
public:
    void Reset(const sim::ArcadeCarState& car, const sim::TrackSpline& track) noexcept;

    void CycleMode() noexcept {
        mode_ = static_cast<CameraViewMode>((static_cast<uint8_t>(mode_) + 1u) % 4u);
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
    float camYawRad_{0.0f};
    float smoothCamY_{2.0f};
    float smoothLatSwing_{0.0f};
    float smoothRollRad_{0.0f};
    float boostBlend_{0.0f};
    float trauma_{0.0f};
    float shakePhase_{0.0f};
    float finishOrbitOffset_{0.0f};
    bool initialized_{false};
};

} // namespace racer::app

#endif // RACER_APP_CHASECAMCONTROLLER_HPP
