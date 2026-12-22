/**
 * @file BeachTerrainHeight.hpp
 * @brief Compatibility wrapper forwarding to BiomeTerrainHeight.hpp.
 */
#ifndef RACER_RENDER_BEACHTERRAINHEIGHT_HPP
#define RACER_RENDER_BEACHTERRAINHEIGHT_HPP

#include "render/BiomeTerrainHeight.hpp"

namespace racer::render {

[[nodiscard]] inline float EvaluateCoastalTerrainHeight(float x, float z, const sim::TrackSpline& track,
                                                        float* outShoreSignedM = nullptr) noexcept {
    return EvaluateBiomeTerrainHeight(x, z, track, "beach", outShoreSignedM);
}

} // namespace racer::render

#endif // RACER_RENDER_BEACHTERRAINHEIGHT_HPP
