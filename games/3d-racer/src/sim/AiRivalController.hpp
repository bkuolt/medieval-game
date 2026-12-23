/**
 * @file AiRivalController.hpp
 * @brief 5 AI rival racers with look-ahead spline steering, corner auto-drift, overtaking, and fair rubberbanding.
 */
#ifndef RACER_SIM_AIRIVALCONTROLLER_HPP
#define RACER_SIM_AIRIVALCONTROLLER_HPP

#include "sim/ArcadeCar.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace racer::sim {

struct AiRivalProfile {
    std::string name{};
    std::string model{};
    glm::vec3 tint{1.0f};
    float baseSkill{0.92f};
    float preferredLaneD{0.0f};
    float aggression{0.5f};
};

struct AiRivalEntity {
    int32_t id{0};
    AiRivalProfile profile{};
    ArcadeCar car{};
    ArcadeCarState prevState{};
    int32_t lap{1};
    uint8_t sectorMask{0};
    double totalProgressS{0.0};
    float targetLaneD{0.0f};
    float laneChangeTimer{0.0f};
    float nearMissCooldown{0.0f};
    int32_t hardImpactCount{0};
};

class AiRivalController {
public:
    static constexpr size_t kNumRivals{5u};

    void Reset(const CarConfig& baseConfig, const TrackSpline& track, int32_t totalLaps = 3) noexcept;

    void Step(float dt, const TrackSpline& track, bool controlsLocked, double playerProgressS,
              float playerD, int32_t totalLaps, float wetGripFactor) noexcept;

    [[nodiscard]] const std::array<AiRivalEntity, kNumRivals>& GetRivals() const noexcept { return rivals_; }
    [[nodiscard]] std::array<AiRivalEntity, kNumRivals>& GetRivalsMutable() noexcept { return rivals_; }

private:
    std::array<AiRivalEntity, kNumRivals> rivals_{};
    std::vector<SimEvent> scratchEvents_{};
};

} // namespace racer::sim

#endif // RACER_SIM_AIRIVALCONTROLLER_HPP
