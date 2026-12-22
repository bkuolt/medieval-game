/**
 * @file BeachTerrainHeight.hpp
 * @brief Shared deterministic coastal heightfield used by BeachTerrainPass, OceanPass, and Prop placement.
 */
#ifndef RACER_RENDER_BEACHTERRAINHEIGHT_HPP
#define RACER_RENDER_BEACHTERRAINHEIGHT_HPP

#include "sim/TrackSpline.hpp"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace racer::render {

namespace detail {

[[nodiscard]] inline float Hash2D(float x, float z) noexcept {
    const float h{std::sin(x * 127.1f + z * 311.7f) * 43758.5453123f};
    return h - std::floor(h);
}

[[nodiscard]] inline float ValueNoise2D(float x, float z) noexcept {
    const float ix{std::floor(x)};
    const float iz{std::floor(z)};
    const float fx{x - ix};
    const float fz{z - iz};
    const float ux{fx * fx * (3.0f - 2.0f * fx)};
    const float uz{fz * fz * (3.0f - 2.0f * fz)};
    const float a{Hash2D(ix, iz)};
    const float b{Hash2D(ix + 1.0f, iz)};
    const float c{Hash2D(ix, iz + 1.0f)};
    const float d{Hash2D(ix + 1.0f, iz + 1.0f)};
    return glm::mix(glm::mix(a, b, ux), glm::mix(c, d, ux), uz);
}

[[nodiscard]] inline float Fbm2D(float x, float z) noexcept {
    float sum{0.0f};
    float amp{0.5f};
    float freq{1.0f};
    for (int i{0}; i < 4; ++i) {
        sum += amp * ValueNoise2D(x * freq, z * freq);
        freq *= 2.03f;
        amp *= 0.5f;
    }
    return sum;
}

[[nodiscard]] inline float SmoothStep(float e0, float e1, float x) noexcept {
    const float t{std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f)};
    return t * t * (3.0f - 2.0f * t);
}

} // namespace detail

/**
 * @brief Evaluates the deterministic coastal height (meters) for Coral Coast Loop.
 *        East/Northeast slopes smoothly into the ocean (y < 0); West/South rises into ochre cliffs;
 *        a headland at (280, -420) sits near y = 14 m for the lighthouse landmark.
 */
[[nodiscard]] inline float EvaluateCoastalTerrainHeight(float x, float z, const sim::TrackSpline& track,
                                                        float* outShoreSignedM = nullptr) noexcept {
    const float ridgeNoise{detail::Fbm2D(x * 0.0045f + 3.1f, z * 0.0045f - 1.7f)};
    const float detailNoise{detail::Fbm2D(x * 0.022f - 4.0f, z * 0.022f + 2.5f)};

    // Coastline: West (-X) rises into faceted ochre cliffs; East (+X) opens into golden sand and turquoise ocean.
    const float coastCoord{x + (-z - 320.0f) * 0.08f + (ridgeNoise - 0.5f) * 30.0f};
    const float landFactor{detail::SmoothStep(56.0f, -14.0f, coastCoord)};

    // Base beach shelf + inland ochre cliff climb strictly set back on the west/inland side
    const float beachY{glm::mix(-5.6f, 1.75f, landFactor)};
    const float cliffMask{detail::SmoothStep(-36.0f, -135.0f, coastCoord)};
    float cliffHeight{cliffMask * (11.0f + 22.0f * ridgeNoise + 4.5f * detailNoise)};

    // Lighthouse headland bump near (280, -420)
    const float dxL{x - 280.0f};
    const float dzL{z + 420.0f};
    const float distLighthouse{std::sqrt(dxL * dxL + dzL * dzL)};
    const float headland{14.5f * (1.0f - detail::SmoothStep(24.0f, 92.0f, distLighthouse))};

    float trackDistM{999.0f};
    sim::TrackProjection proj{};
    const bool hasTrack{track.IsBuilt()};
    if (hasTrack) {
        proj = track.ProjectPoint(glm::vec3{x, 0.0f, z}, -1.0f);
        trackDistM = std::abs(proj.d);
        const float halfW{proj.sample.width * 0.5f};
        // Set cliff walls cleanly back from road corridor so mesh triangles never bridge barriers
        cliffHeight *= detail::SmoothStep(halfW + 10.0f, halfW + 34.0f, trackDistM);
    }

    float y{std::max(beachY + cliffHeight, headland)};

    // Carve wide smooth corridor around non-bridge track sections so terrain never clips over barriers
    if (hasTrack && !proj.sample.isElevatedBridge) {
        const float halfW{proj.sample.width * 0.5f};
        if (trackDistM < halfW + 26.0f) {
            const float corridorBlend{1.0f - detail::SmoothStep(halfW + 6.5f, halfW + 26.0f, trackDistM)};
            const float targetY{proj.trackY - 0.35f};
            y = glm::mix(y, std::min(y, targetY), corridorBlend);
        }
    }

    if (outShoreSignedM) {
        *outShoreSignedM = y;
    }
    return y;
}

} // namespace racer::render

#endif // RACER_RENDER_BEACHTERRAINHEIGHT_HPP
