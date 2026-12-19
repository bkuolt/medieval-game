/**
 * @file TerrainWorld.hpp
 * @brief Platform-neutral 256x256 settlement heightmap, river channel, and RGBA8 splatmap.
 */
#ifndef MEDIEVAL_SIM_TERRAINWORLD_HPP
#define MEDIEVAL_SIM_TERRAINWORLD_HPP

#include "core/Types.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <span>
#include <vector>

namespace medieval::sim {

/**
 * @brief Deterministic river centerline Z coordinate for a given world X in meters.
 */
[[nodiscard]] float RiverCenterZ(float x) noexcept;

/**
 * @brief Deterministic valley height function in meters for world (x, z) in [-128, 128].
 */
[[nodiscard]] float ComputeValleyHeight(float x, float z) noexcept;

/**
 * @class TerrainWorld
 * @brief Manages the 257x257 heightmap, 4x4 render chunk bounds, and 256x256 RGBA8 splatmap.
 */
class TerrainWorld {
public:
    static constexpr int kWorldSizeMeters = 256;
    static constexpr int kHalfSizeMeters = 128;
    static constexpr int kGridDim = 257;       ///< Height samples per axis (1.0 m spacing).
    static constexpr int kSplatDim = 256;      ///< Splatmap texels per axis.
    static constexpr int kChunksPerAxis = 4;   ///< 4x4 = 16 chunks of 64x64 m.
    static constexpr int kChunkQuads = 64;     ///< Quads per chunk edge (65x65 vertices).
    static constexpr float kWaterLevel = -0.8f;

    TerrainWorld();

    /**
     * @brief Rebuilds the heightmap, chunk AABBs, and initial procedural splatmap.
     */
    void Initialize();

    /**
     * @brief Bilinearly interpolated terrain height in meters at world (x, z).
     */
    [[nodiscard]] float HeightAt(float x, float z) const noexcept;

    /**
     * @brief Central-difference terrain surface normal at world (x, z).
     */
    [[nodiscard]] glm::vec3 NormalAt(float x, float z) const noexcept;

    /**
     * @brief Paints a circular dirt or cobblestone road brush onto the splatmap.
     */
    void PaintRoad(int gx, int gz, int radiusCells, bool cobble = false);

    /**
     * @brief Paints a rectangular plaza/foundation footprint on the splatmap.
     */
    void PaintRect(int minGx, int minGz, int maxGx, int maxGz, uint8_t r, uint8_t g, uint8_t b, uint8_t a);

    [[nodiscard]] bool IsSplatmapDirty() const noexcept { return splatmapDirty_; }
    void ClearSplatmapDirty() noexcept { splatmapDirty_ = false; }

    [[nodiscard]] std::span<const uint8_t> SplatmapRgba() const noexcept { return splatmapRgba_; }
    [[nodiscard]] const bgl::core::AABB& GetChunkBounds(int chunkX, int chunkZ) const noexcept;

private:
    std::vector<float> heights_{};
    std::vector<uint8_t> splatmapRgba_{};
    std::array<bgl::core::AABB, kChunksPerAxis * kChunksPerAxis> chunkBounds_{};
    bool splatmapDirty_{true};
};

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_TERRAINWORLD_HPP
