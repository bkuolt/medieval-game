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

/**
 * @brief Surface classification controlling buildability and A* movement cost on each cell.
 */
enum class CellKind : uint8_t {
    Grass = 0,        ///< Walkable open meadow.
    RoadDirt,         ///< Worn dirt road (reduced movement cost).
    RoadCobble,       ///< Paved cobblestone road (fastest movement speed).
    Bridge,           ///< Walkable span crossing water.
    Water,            ///< Impassable water; valid host for bridge placement.
    Cliff,            ///< Impassable steep slope or cliff face.
    BuildingFootprint ///< Occupied by a placed building.
};

/**
 * @class NavGrid
 * @brief 256×256 buildability and zero-allocation 8-way A* pathfinding grid derived from @ref TerrainWorld.
 */
class NavGrid {
public:
    static constexpr int kDim = TerrainWorld::kSplatDim;         ///< Grid resolution per axis (cells).
    static constexpr int kHalf = TerrainWorld::kHalfSizeMeters; ///< Half-extent in meters (`[-128, 128)`).

    NavGrid();

    /** @brief Rebuilds walkability and cliff flags from the supplied terrain heightfield. */
    void InitFromTerrain(const TerrainWorld& terrain);

    /** @brief Converts world XZ coordinates (meters) to clamped grid cell indices. */
    [[nodiscard]] static glm::ivec2 WorldToGrid(float wx, float wz) noexcept;
    /** @brief Returns the world XZ center of the given grid cell. */
    [[nodiscard]] static glm::vec2 GridToWorldCenter(glm::ivec2 grid) noexcept;
    /** @brief Checks whether `(gx, gz)` lies within `[0, kDim)`. */
    [[nodiscard]] static bool InBounds(int gx, int gz) noexcept;

    /** @brief Returns the surface kind at `(gx, gz)` (or @ref CellKind::Cliff if out of bounds). */
    [[nodiscard]] CellKind GetCell(int gx, int gz) const noexcept;
    /** @brief Overwrites the surface kind at `(gx, gz)`. */
    void SetCell(int gx, int gz, CellKind kind);
    /** @brief Returns `true` if villagers can traverse `(gx, gz)`. */
    [[nodiscard]] bool IsWalkable(int gx, int gz) const noexcept;
    /** @brief Returns the A* step cost multiplier for `(gx, gz)`. */
    [[nodiscard]] float MovementCost(int gx, int gz) const noexcept;
    /** @brief Returns the villager walking speed multiplier on `(gx, gz)`. */
    [[nodiscard]] float SpeedMultiplier(int gx, int gz) const noexcept;

    /**
     * @brief Tests whether a `w × d` footprint centered at `(centerGx, centerGz)` is valid for placement.
     * @param centerGx Footprint center X index on the navigation grid.
     * @param centerGz Footprint center Z index on the navigation grid.
     * @param w Footprint width in grid cells.
     * @param d Footprint depth in grid cells.
     * @param bridgeMode When `true`, permits placement over water cells.
     */
    [[nodiscard]] bool CanPlaceFootprint(int centerGx, int centerGz, int w, int d,
                                         bool bridgeMode = false) const noexcept;
    /** @brief Marks a building or bridge footprint on the navigation grid while keeping `entryCell` reachable. */
    void SetBuildingFootprint(int centerGx, int centerGz, int w, int d, glm::ivec2 entryCell, bool isBridge = false);
    /** @brief Clears a previously occupied footprint and restores cell kinds from `terrain`. */
    void ClearBuildingFootprint(int centerGx, int centerGz, int w, int d, const TerrainWorld& terrain);

    /**
     * @brief 8-way A* pathfinding without corner-cutting (max 4096 node expansions).
     *        Automatically snaps blocked start/goal to the nearest walkable neighbor.
     */
    [[nodiscard]] std::optional<std::vector<glm::ivec2>> FindPath(glm::ivec2 start, glm::ivec2 goal) const;

    /** @brief Finds the nearest walkable cell within `maxRadius` Chebyshev distance of `origin`. */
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
