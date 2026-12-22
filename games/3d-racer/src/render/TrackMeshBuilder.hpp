/**
 * @file TrackMeshBuilder.hpp
 * @brief Procedural chunked 3D track mesh generator (asphalt, 3D curbs, barriers, shoulders, boost pads, and shadow
 * casters).
 */
#ifndef RACER_RENDER_TRACKMESHBUILDER_HPP
#define RACER_RENDER_TRACKMESHBUILDER_HPP

#include "core/Types.hpp"
#include "sim/RacerTypes.hpp"
#include "sim/TrackSpline.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace racer::render {

struct TrackVertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    glm::vec4 attrs{0.0f}; ///< x = surfaceId (0..5), y = curvature, z = side (-1/+1), w = ao
};
static_assert(sizeof(TrackVertex) == 48, "TrackVertex must be 48 bytes");

struct TrackChunkGeometry {
    bgl::core::AABB bounds{};
    std::vector<TrackVertex> vertices{};
    std::vector<uint32_t> indices{};
    std::vector<uint32_t> shadowIndices{}; ///< Barriers + elevated bridge deck only (avoids asphalt self-shadow acne)
};

class TrackMeshBuilder {
public:
    static constexpr float kChunkLengthM{150.0f};

    [[nodiscard]] static std::vector<TrackChunkGeometry> Build(const sim::TrackSpline& track,
                                                               const std::vector<sim::BoostPadDef>& boostPads);
};

} // namespace racer::render

#endif // RACER_RENDER_TRACKMESHBUILDER_HPP
