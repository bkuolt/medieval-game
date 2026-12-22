/**
 * @file BiomeTerrainHeight.hpp
 * @brief Deterministic multi-biome terrain heightfield (Beach, Alpine, Canyon) shared by Terrain, Ocean, and Props.
 */
#ifndef RACER_RENDER_BIOMETERRAINHEIGHT_HPP
#define RACER_RENDER_BIOMETERRAINHEIGHT_HPP

#include "sim/TrackSpline.hpp"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <string_view>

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

[[nodiscard]] inline int BiomeNameToId(std::string_view biomeName) noexcept {
    if (biomeName == "alpine") {
        return 1;
    }
    if (biomeName == "canyon") {
        return 2;
    }
    if (biomeName == "city") {
        return 3;
    }
    return 0; // "beach"
}

/**
 * @brief Evaluates deterministic height (meters) for Beach, Alpine, or Canyon biomes.
 */
[[nodiscard]] inline float EvaluateBiomeTerrainHeight(float x, float z, const sim::TrackSpline& track,
                                                      std::string_view biomeName = "beach",
                                                      float* outShoreSignedM = nullptr) noexcept {
    const float ridgeNoise{detail::Fbm2D(x * 0.0042f + 3.1f, z * 0.0042f - 1.7f)};
    const float detailNoise{detail::Fbm2D(x * 0.020f - 4.0f, z * 0.020f + 2.5f)};

    float trackDistM{999.0f};
    sim::TrackProjection proj{};
    const bool hasTrack{track.IsBuilt()};
    if (hasTrack) {
        proj = track.ProjectPoint(glm::vec3{x, 0.0f, z}, -1.0f);
        trackDistM = std::abs(proj.d);
    }

    float y{0.0f};

    if (biomeName == "alpine") {
        // Dramatic alpine valley (-28..+85 m), steep granite walls, mountain lake basin, distant peaks (+180 m)
        const float lakeDx{x - 245.0f};
        const float lakeDz{z + 250.0f};
        const float distLake{std::sqrt(lakeDx * lakeDx + lakeDz * lakeDz)};
        const float lakeMask{1.0f - detail::SmoothStep(85.0f, 240.0f, distLake)};

        const float distCenter{std::sqrt((x - 180.0f) * (x - 180.0f) + (z + 170.0f) * (z + 170.0f))};
        const float valleyRim{detail::SmoothStep(320.0f, 980.0f, distCenter)};
        const float ridged{1.0f - std::abs(ridgeNoise * 2.0f - 1.0f)};
        const float baseMeadow{6.0f + 16.0f * ridgeNoise + 3.5f * detailNoise};
        const float mountainWalls{valleyRim * (45.0f + 115.0f * ridged * ridged + 22.0f * detailNoise)};
        y = glm::mix(baseMeadow + mountainWalls, -22.0f, lakeMask);
    } else if (biomeName == "canyon") {
        // Desert plateau (0..4 m) with stepped sandstone terraced mesas rising up to +36 m
        const float mesaNoise{detail::Fbm2D(x * 0.0032f - 2.3f, z * 0.0032f + 5.1f)};
        const float distCenter{std::sqrt((x - 170.0f) * (x - 170.0f) + (z + 165.0f) * (z + 165.0f))};
        const float outerRim{detail::SmoothStep(340.0f, 760.0f, distCenter)};
        const float rawMesa{detail::SmoothStep(0.54f, 0.68f, mesaNoise) * 28.0f + outerRim * (14.0f + 22.0f * ridgeNoise)};
        // Stepped geological terraces
        const float terraced{std::floor(rawMesa / 6.0f) * 6.0f +
                             detail::SmoothStep(0.15f, 0.85f, std::fmod(std::max(0.0f, rawMesa), 6.0f) / 6.0f) * 6.0f};
        const float desertFloor{0.8f + 2.4f * detailNoise};
        y = desertFloor + terraced;
    } else if (biomeName == "city") {
        // Bay Bridge Metro: flat urban quay west of x = 250 m dropping sharply into harbor bay (-6.5 m)
        const float quayEdge{x - (250.0f + std::sin(z * 0.005f) * 32.0f)};
        const float bayMask{detail::SmoothStep(-6.0f, 10.0f, quayEdge)};
        y = glm::mix(1.9f + 0.35f * detailNoise, -6.5f, bayMask);
    } else {
        // Beach: curved bay dropping sharply to -7.5 m for vivid turquoise water, terraced west cliffs, distant mountains (+45..75 m)
        const float bayCurve{std::sin(z * 0.0045f) * 24.0f};
        const float coastCoord{x + (-z - 310.0f) * 0.075f + bayCurve + (ridgeNoise - 0.5f) * 28.0f};
        const float landFactor{detail::SmoothStep(48.0f, -12.0f, coastCoord)};

        const float beachY{glm::mix(-7.5f, 1.85f, landFactor)};
        const float cliffMask{detail::SmoothStep(-32.0f, -125.0f, coastCoord)};
        float cliffHeight{cliffMask * (12.0f + 24.0f * ridgeNoise + 4.5f * detailNoise)};

        // Distant horizon coastal mountains on the far inland/west side (+45..75 m)
        const float distMountMask{detail::SmoothStep(-240.0f, -680.0f, coastCoord)};
        const float distantMountains{distMountMask * (32.0f + 42.0f * ridgeNoise)};

        // Lighthouse headland bump near (280, -420)
        const float dxL{x - 280.0f};
        const float dzL{z + 420.0f};
        const float distLighthouse{std::sqrt(dxL * dxL + dzL * dzL)};
        const float headland{14.5f * (1.0f - detail::SmoothStep(24.0f, 92.0f, distLighthouse))};

        if (hasTrack) {
            const float halfW{proj.sample.width * 0.5f};
            cliffHeight *= detail::SmoothStep(halfW + 10.0f, halfW + 34.0f, trackDistM);
        }
        y = std::max(beachY + cliffHeight + distantMountains, headland);
    }

    // Carve smooth roadbed corridor around non-bridge track sections so terrain never clips over barriers
    if (hasTrack && !proj.sample.isElevatedBridge) {
        const float halfW{proj.sample.width * 0.5f};
        if (trackDistM < halfW + 26.0f) {
            const float corridorBlend{1.0f - detail::SmoothStep(halfW + 6.5f, halfW + 26.0f, trackDistM)};
            const float targetY{proj.trackY - 0.35f};
            y = glm::mix(y, targetY, corridorBlend);
        }
    }

    if (outShoreSignedM) {
        *outShoreSignedM = y;
    }
    return y;
}

} // namespace racer::render

#endif // RACER_RENDER_BIOMETERRAINHEIGHT_HPP
