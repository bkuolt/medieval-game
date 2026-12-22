/**
 * @file TrackSpline.hpp
 * @brief Closed centripetal Catmull-Rom track spline with 1 m uniform arc-length resampling and 2D spatial grid.
 */
#ifndef RACER_SIM_TRACKSPLINE_HPP
#define RACER_SIM_TRACKSPLINE_HPP

#include "core/Types.hpp"
#include "sim/RacerTypes.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <unordered_map>
#include <vector>

namespace racer::sim {

struct TrackSample {
    glm::vec3 pos{0.0f};
    glm::vec3 tangent{0.0f, 0.0f, -1.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    float width{14.0f};
    float bankRad{0.0f};
    float curvature{0.0f}; ///< Signed horizontal curvature kappa (rad/m)
    bool curbLeft{false};
    bool curbRight{false};
    BarrierType barrierLeft{BarrierType::ConcreteCyanWhite};
    BarrierType barrierRight{BarrierType::ConcreteCyanWhite};
    bool isElevatedBridge{false};
    bool isTunnel{false};
    float runoffWidthM{0.0f};
};

struct TrackProjection {
    float s{0.0f};
    float d{0.0f};
    float trackY{0.0f};
    TrackSample sample{};
    float distSq{0.0f};
};

class TrackSpline {
public:
    bgl::core::Result<void> Build(const std::vector<TrackControlPoint>& points,
                                  const std::vector<BoostPadDef>& boostPads = {});

    [[nodiscard]] bool IsBuilt() const noexcept { return !samples_.empty() && totalLength_ > 0.0f; }
    [[nodiscard]] float GetTotalLength() const noexcept { return totalLength_; }
    [[nodiscard]] float GetSampleSpacing() const noexcept { return sampleSpacing_; }
    [[nodiscard]] size_t GetSampleCount() const noexcept { return samples_.size(); }
    [[nodiscard]] const std::vector<TrackSample>& GetSamples() const noexcept { return samples_; }
    [[nodiscard]] const std::vector<BoostPadDef>& GetBoostPads() const noexcept { return boostPads_; }

    [[nodiscard]] float WrapS(float s) const noexcept;
    [[nodiscard]] float SignedDeltaS(float fromS, float toS) const noexcept;
    [[nodiscard]] TrackSample EvaluateAtS(float s) const noexcept;
    [[nodiscard]] TrackProjection ProjectPoint(const glm::vec3& worldPos, float hintS = -1.0f) const noexcept;
    [[nodiscard]] int32_t CheckBoostPad(float prevS, float currS, float d) const noexcept;

private:
    static constexpr float kGridCellSizeM{25.0f};

    [[nodiscard]] static int64_t PackCellKey(int32_t cx, int32_t cz) noexcept {
        return (static_cast<int64_t>(cx) << 32) | static_cast<uint32_t>(cz);
    }

    [[nodiscard]] TrackProjection FinalizeProjection(const glm::vec3& worldPos, size_t bestIdx) const noexcept;

    std::vector<TrackSample> samples_{};
    std::vector<BoostPadDef> boostPads_{};
    float totalLength_{0.0f};
    float sampleSpacing_{1.0f};
    std::unordered_map<int64_t, std::vector<uint32_t>> spatialGrid_{};
};

} // namespace racer::sim

#endif // RACER_SIM_TRACKSPLINE_HPP
