/**
 * @file ChaseCamController.hpp
 * @brief Velocity-aligned arcade chase camera with terrain clamp, speed/boost FOV, roll, trauma shake, and finish
 * orbit.
 */
#ifndef RACER_APP_CHASECAMCONTROLLER_HPP
#define RACER_APP_CHASECAMCONTROLLER_HPP

#include "core/Camera.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <span>

namespace racer::app {

class ChaseCamController {
public:
    void Reset(const sim::ArcadeCarState& car, const sim::TrackSpline& track) noexcept;

    void Update(bgl::core::Camera& camera, const sim::CarCameraConfig& cfg, const sim::ArcadeCarState& car,
                const sim::RaceSessionState& session, const sim::TrackSpline& track,
                std::span<const sim::SimEvent> events, float dt, bool lookBack, float floorSurfaceY) noexcept;

private:
    float camYawRad_{0.0f};
    float boostBlend_{0.0f};
    float trauma_{0.0f};
    float shakePhase_{0.0f};
    float finishOrbitOffset_{0.0f};
    bool initialized_{false};
};

} // namespace racer::app

#endif // RACER_APP_CHASECAMCONTROLLER_HPP
