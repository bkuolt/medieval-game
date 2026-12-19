/**
 * @file NavGrid.hpp
 * @brief 256x256 settlement buildability & A* pathfinding grid with road tiers and bridges.
 */
#ifndef MEDIEVAL_SIM_NAVGRID_HPP
#define MEDIEVAL_SIM_NAVGRID_HPP

#include "sim/TerrainWorld.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

namespace medieval::sim {

enum class CellKind : uint8_t { Grass = 0, RoadDirt, RoadCobble, Bridge, Water, Cliff, BuildingFootprint };

class NavGrid {
public:
    static constexpr int kDim = TerrainWorld::kSplatDim;
    static constexpr int kHalf = TerrainWorld::kHalfSizeMeters;

    NavGrid();

    void InitFromTerrain(const TerrainWorld& terrain);

    [[nodiscard]] static glm::ivec2 WorldToGrid(float wx, float wz) noexcept;
    [[nodiscard]] static glm::vec2 GridToWorldCenter(glm::ivec2 grid) noexcept;
    [[nodiscard]] static bool InBounds(int gx, int gz) noexcept;

    [[nodiscard]] CellKind GetCell(int gx, int gz) const noexcept;
    void SetCell(int gx, int gz, CellKind kind);
    [[nodiscard]] bool IsWalkable(int gx, int gz) const noexcept;
    [[nodiscard]] float MovementCost(int gx, int gz) const noexcept;
    [[nodiscard]] float SpeedMultiplier(int gx, int gz) const noexcept;

    [[nodiscard]] bool CanPlaceFootprint(int centerGx, int centerGz, int w, int d,
                                         bool bridgeMode = false) const noexcept;
    void SetBuildingFootprint(int centerGx, int centerGz, int w, int d, glm::ivec2 entryCell, bool isBridge = false);
    void ClearBuildingFootprint(int centerGx, int centerGz, int w, int d, const TerrainWorld& terrain);

    /**
     * @brief 8-way A* pathfinding without corner-cutting (max 4096 node expansions).
     *        Automatically snaps blocked start/goal to nearest walkable neighbor.
     */
    [[nodiscard]] std::optional<std::vector<glm::ivec2>> FindPath(glm::ivec2 start, glm::ivec2 goal) const;

    [[nodiscard]] std::optional<glm::ivec2> FindNearestWalkable(glm::ivec2 origin, int maxRadius = 6) const noexcept;

private:
    struct AStarScratch {
        struct OpenNode {
            int idx;
            float f;
            bool operator>(const OpenNode& o) const noexcept { return f > o.f; }
        };
        std::vector<float> gScore{};
        std::vector<int> cameFrom{};
        std::vector<uint32_t> closedGen{};
        std::vector<uint32_t> seenGen{};
        std::vector<OpenNode> heap{};
        uint32_t gen{0};
    };

    std::vector<CellKind> cells_{};
    mutable AStarScratch scratch_{};
};

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_NAVGRID_HPP
