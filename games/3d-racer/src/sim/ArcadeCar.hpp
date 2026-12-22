/**
 * @file ArcadeCar.hpp
 * @brief 120 Hz arcade drift vehicle physics (OutRun x Ridge Racer feel), WallSlide, Boost, and chassis spring-damper.
 */
#ifndef RACER_SIM_ARCADECAR_HPP
#define RACER_SIM_ARCADECAR_HPP

#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <vector>

namespace racer::sim {

class ArcadeCar {
public:
    void Reset(const CarConfig& config, const TrackSpline& track, float startS = 2.0f, float startD = 0.0f) noexcept;

    void Step(float dt, const CarControlInput& input, const TrackSpline& track, bool controlsLocked,
              std::vector<SimEvent>& outEvents);

    void ApplyStartBoostImpulse(float impulseKmh) noexcept;
    void SetSlipstreamStrength(float strength01) noexcept { slipstreamStrength_ = std::clamp(strength01, 0.0f, 1.0f); }
    void SetWetGripFactor(float gripFactor) noexcept { wetGripFactor_ = std::clamp(gripFactor, 0.55f, 1.0f); }
    void ApplyExternalBump(float deltaD, float speedLossFrac, const TrackSpline& track) noexcept;

    [[nodiscard]] const ArcadeCarState& GetState() const noexcept { return state_; }
    [[nodiscard]] const CarConfig& GetConfig() const noexcept { return config_; }
    void SetConfig(const CarConfig& config) noexcept { config_ = config; }

    [[nodiscard]] static glm::vec3 ForwardXZ(float yawRad) noexcept;
    [[nodiscard]] static glm::vec3 RightXZ(float yawRad) noexcept;
    [[nodiscard]] static float WrapAnglePi(float rad) noexcept;

private:
    struct SpringDamper1D {
        float value{0.0f};
        float velocity{0.0f};
        void Reset() noexcept {
            value = 0.0f;
            velocity = 0.0f;
        }
        float Step(float target, float stiffness, float damping, float dt) noexcept;
    };

    void UpdateChassisTransform(const TrackSample& sample, float dt, float steerInput, float accelMs2) noexcept;
    void ResetToCenterline(const TrackSpline& track, float resetSpeedKmh) noexcept;

    CarConfig config_{};
    ArcadeCarState state_{};

    float prevThrottle_{0.0f};
    float wallImpactCooldown_{0.0f};
    float closeWallBonusCooldown_{0.0f};
    float curbBonusCooldown_{0.0f};
    float stuckTimer_{0.0f};
    float respawnHoldTimer_{0.0f};
    int32_t lastDriftDir_{0};

    float smoothedTurnRate_{0.0f};
    float slipstreamStrength_{0.0f};
    float wetGripFactor_{1.0f};
    float wheelAirSpinRate_{0.0f};
    float landingReboundTimer_{0.0f};
    float prevTrackY_{0.0f};
    float prevGroundSlopeVel_{0.0f};

    SpringDamper1D pitchSpring_{};
    SpringDamper1D rollSpring_{};
    SpringDamper1D heaveSpring_{};
    SpringDamper1D steerSpring_{};
    std::array<SpringDamper1D, 4> wheelSprings_{};
};

} // namespace racer::sim

#endif // RACER_SIM_ARCADECAR_HPP
