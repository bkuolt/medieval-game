/**
 * @file TerrainWorld.hpp
 * @brief Platform-neutral 256x256 settlement heightmap, sculpting, splatmap, and JSON persistence.
 */
#ifndef MEDIEVAL_SIM_TERRAINWORLD_HPP
#define MEDIEVAL_SIM_TERRAINWORLD_HPP

#include "core/Types.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace medieval::sim {

[[nodiscard]] float RiverCenterZ(float x) noexcept;
[[nodiscard]] float TributaryCenterZ(float x) noexcept;
[[nodiscard]] float ComputeValleyHeight(float x, float z, uint32_t seed = 42019u) noexcept;

class TerrainWorld {
public:
    static constexpr int kWorldSizeMeters = 256;
    static constexpr int kHalfSizeMeters = 128;
    static constexpr int kGridDim = 257;
    static constexpr int kSplatDim = 256;
    static constexpr int kHiResSplatDim = 512;
    static constexpr int kChunksPerAxis = 4;
    static constexpr int kChunkQuads = 64;
    static constexpr float kWaterLevel = -0.8f;

    TerrainWorld();

    void Initialize(uint32_t seed = 42019u);

    [[nodiscard]] float HeightAt(float x, float z) const noexcept;
    [[nodiscard]] glm::vec3 NormalAt(float x, float z) const noexcept;

    void PaintRoad(int gx, int gz, int radiusCells, bool cobble = false);
    void PaintRect(int minGx, int minGz, int maxGx, int maxGz, uint8_t r, uint8_t g, uint8_t b, uint8_t a);

    /**
     * @brief Live terrain sculpting brush (raises/lowers heights and updates rock splat on steep slopes).
     */
    void SculptHeight(int gx, int gz, int radiusCells, float deltaMeters);
    void FlattenHeight(int gx, int gz, int radiusCells);
    void FlattenFootprint(int centerGx, int centerGz, int halfX, int halfZ);
    void CarveRoadRamp(int gx0, int gz0, int gx1, int gz1, float halfWidth = 2.2f);
    void AccumulateDesireHeat(float worldX, float worldZ, float amount);
    void FlushDesireWearToSplat();
    void BakeContactAoBox(float worldX, float worldZ, float halfX, float halfZ, float strength = 0.28f);
    void BakeContactAoCircle(float worldX, float worldZ, float radiusMeters, float strength = 0.24f);

    [[nodiscard]] bool IsSplatmapDirty() const noexcept { return splatmapDirty_; }
    void ClearSplatmapDirty() noexcept { splatmapDirty_ = false; }

    [[nodiscard]] bool IsAoDirty() const noexcept { return aoDirty_; }
    void ClearAoDirty() noexcept { aoDirty_ = false; }

    [[nodiscard]] bool IsHeightDirty() const noexcept { return heightDirty_; }
    [[nodiscard]] uint16_t DirtyChunkMask() const noexcept { return dirtyChunkMask_; }
    void ClearHeightDirty() noexcept {
        heightDirty_ = false;
        dirtyChunkMask_ = 0u;
    }

    [[nodiscard]] std::span<const uint8_t> SplatmapRgba() const noexcept { return splatmapRgba_; }
    [[nodiscard]] std::span<const uint8_t> HiResSplatmapRgba() const noexcept { return hiResSplatRgba_; }
    [[nodiscard]] std::span<const uint8_t> ContactAoR8() const noexcept { return contactAoR8_; }
    [[nodiscard]] std::span<const float> Heights() const noexcept { return heights_; }
    [[nodiscard]] const bgl::core::AABB& GetChunkBounds(int chunkX, int chunkZ) const noexcept;
    [[nodiscard]] uint32_t GetSeed() const noexcept { return seed_; }

    [[nodiscard]] std::string SerializeLandscapeJson() const;
    bgl::core::Result<void> DeserializeLandscapeJson(std::string_view jsonText);

private:
    void RecomputeChunkBounds();
    void MarkChunkDirtyForGrid(int gx, int gz, int radiusCells) noexcept;
    void UpdateRockSplatAround(int gx, int gz, int radiusCells);
    void PaintHiResDisc(float worldX, float worldZ, float radiusMeters, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void RebuildHiResFromCoarse();

    uint32_t seed_{42019u};
    std::vector<float> heights_{};
    std::vector<float> desireHeat_{};
    std::vector<uint8_t> splatmapRgba_{};
    std::vector<uint8_t> hiResSplatRgba_{};
    std::vector<uint8_t> contactAoR8_{};
    std::array<bgl::core::AABB, kChunksPerAxis * kChunksPerAxis> chunkBounds_{};
    uint16_t dirtyChunkMask_{0xFFFFu};
    bool splatmapDirty_{true};
    bool aoDirty_{true};
    bool heightDirty_{true};
};

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_TERRAINWORLD_HPP
