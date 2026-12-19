/**
 * @file NavGrid.cpp
 * @brief Implementation of 256x256 NavGrid and octile-heuristic A* pathfinding.
 */
#include "sim/NavGrid.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>

namespace medieval::sim {

NavGrid::NavGrid() : cells_(static_cast<size_t>(kDim) * kDim, CellKind::Grass) {}

void NavGrid::InitFromTerrain(const TerrainWorld& terrain) {
    cells_.assign(static_cast<size_t>(kDim) * kDim, CellKind::Grass);
    for (int gz{0}; gz < kDim; ++gz) {
        const float wz{static_cast<float>(gz - kHalf) + 0.5f};
        for (int gx{0}; gx < kDim; ++gx) {
            const float wx{static_cast<float>(gx - kHalf) + 0.5f};
            const float h{terrain.HeightAt(wx, wz)};
            const glm::vec3 n{terrain.NormalAt(wx, wz)};
            CellKind k{CellKind::Grass};
            if (h < TerrainWorld::kWaterLevel + 0.15f) {
                k = CellKind::Water;
            } else if (n.y < 0.88f) {
                k = CellKind::Cliff;
            }
            cells_[static_cast<size_t>(gz) * kDim + static_cast<size_t>(gx)] = k;
        }
    }
}

glm::ivec2 NavGrid::WorldToGrid(float wx, float wz) noexcept {
    const int gx{std::clamp(static_cast<int>(std::floor(wx + static_cast<float>(kHalf))), 0, kDim - 1)};
    const int gz{std::clamp(static_cast<int>(std::floor(wz + static_cast<float>(kHalf))), 0, kDim - 1)};
    return {gx, gz};
}

glm::vec2 NavGrid::GridToWorldCenter(glm::ivec2 grid) noexcept {
    return {static_cast<float>(grid.x - kHalf) + 0.5f, static_cast<float>(grid.y - kHalf) + 0.5f};
}

bool NavGrid::InBounds(int gx, int gz) noexcept {
    return gx >= 0 && gx < kDim && gz >= 0 && gz < kDim;
}

CellKind NavGrid::GetCell(int gx, int gz) const noexcept {
    if (!InBounds(gx, gz)) {
        return CellKind::Cliff;
    }
    return cells_[static_cast<size_t>(gz) * kDim + static_cast<size_t>(gx)];
}

void NavGrid::SetCell(int gx, int gz, CellKind kind) {
    if (InBounds(gx, gz)) {
        cells_[static_cast<size_t>(gz) * kDim + static_cast<size_t>(gx)] = kind;
    }
}

bool NavGrid::IsWalkable(int gx, int gz) const noexcept {
    const CellKind k{GetCell(gx, gz)};
    return k == CellKind::Grass || k == CellKind::RoadDirt || k == CellKind::RoadCobble || k == CellKind::Bridge;
}

float NavGrid::MovementCost(int gx, int gz) const noexcept {
    switch (GetCell(gx, gz)) {
        case CellKind::RoadCobble:
            return 0.7f;
        case CellKind::RoadDirt:
        case CellKind::Bridge:
            return 1.0f;
        case CellKind::Grass:
            return 3.0f;
        default:
            return 1e6f;
    }
}

float NavGrid::SpeedMultiplier(int gx, int gz) const noexcept {
    switch (GetCell(gx, gz)) {
        case CellKind::RoadCobble:
            return 1.46f; // ~3.8 m/s
        case CellKind::RoadDirt:
        case CellKind::Bridge:
            return 1.27f; // ~3.3 m/s
        default:
            return 1.0f;  // ~2.6 m/s
    }
}

bool NavGrid::CanPlaceFootprint(int centerGx, int centerGz, int w, int d, bool bridgeMode) const noexcept {
    const int x0{centerGx - w / 2};
    const int z0{centerGz - d / 2};
    bool touchesWater{false};
    for (int dz{0}; dz < d; ++dz) {
        for (int dx{0}; dx < w; ++dx) {
            const int gx{x0 + dx};
            const int gz{z0 + dz};
            if (!InBounds(gx, gz)) {
                return false;
            }
            const CellKind c{GetCell(gx, gz)};
            if (bridgeMode) {
                if (c == CellKind::Water) {
                    touchesWater = true;
                } else if (c == CellKind::BuildingFootprint || c == CellKind::Bridge) {
                    return false;
                }
            } else {
                if (c != CellKind::Grass) {
                    return false;
                }
            }
        }
    }
    return bridgeMode ? touchesWater : true;
}

void NavGrid::SetBuildingFootprint(int centerGx, int centerGz, int w, int d, glm::ivec2 entryCell, bool isBridge) {
    const int x0{centerGx - w / 2};
    const int z0{centerGz - d / 2};
    for (int dz{0}; dz < d; ++dz) {
        for (int dx{0}; dx < w; ++dx) {
            const int gx{x0 + dx};
            const int gz{z0 + dz};
            if (isBridge) {
                SetCell(gx, gz, CellKind::Bridge);
            } else {
                SetCell(gx, gz, CellKind::BuildingFootprint);
            }
        }
    }
    if (!isBridge && InBounds(entryCell.x, entryCell.y)) {
        if (GetCell(entryCell.x, entryCell.y) == CellKind::BuildingFootprint ||
            GetCell(entryCell.x, entryCell.y) == CellKind::Grass) {
            SetCell(entryCell.x, entryCell.y, CellKind::RoadDirt);
        }
    }
}

void NavGrid::ClearBuildingFootprint(int centerGx, int centerGz, int w, int d, const TerrainWorld& terrain) {
    const int x0{centerGx - w / 2};
    const int z0{centerGz - d / 2};
    for (int dz{0}; dz < d; ++dz) {
        for (int dx{0}; dx < w; ++dx) {
            const int gx{x0 + dx};
            const int gz{z0 + dz};
            if (!InBounds(gx, gz)) {
                continue;
            }
            const glm::vec2 wc{GridToWorldCenter({gx, gz})};
            const float h{terrain.HeightAt(wc.x, wc.y)};
            const glm::vec3 n{terrain.NormalAt(wc.x, wc.y)};
            CellKind restored{CellKind::Grass};
            if (h < TerrainWorld::kWaterLevel + 0.15f) {
                restored = CellKind::Water;
            } else if (n.y < 0.88f) {
                restored = CellKind::Cliff;
            }
            SetCell(gx, gz, restored);
        }
    }
}

std::optional<glm::ivec2> NavGrid::FindNearestWalkable(glm::ivec2 origin, int maxRadius) const noexcept {
    if (IsWalkable(origin.x, origin.y)) {
        return origin;
    }
    for (int r{1}; r <= maxRadius; ++r) {
        for (int dz{-r}; dz <= r; ++dz) {
            for (int dx{-r}; dx <= r; ++dx) {
                if (std::abs(dx) != r && std::abs(dz) != r) {
                    continue;
                }
                const int gx{origin.x + dx};
                const int gz{origin.y + dz};
                if (IsWalkable(gx, gz)) {
                    return glm::ivec2{gx, gz};
                }
            }
        }
    }
    return std::nullopt;
}

std::optional<std::vector<glm::ivec2>> NavGrid::FindPath(glm::ivec2 start, glm::ivec2 goal) const {
    const auto sOpt{FindNearestWalkable(start)};
    const auto gOpt{FindNearestWalkable(goal)};
    if (!sOpt || !gOpt) {
        return std::nullopt;
    }
    const glm::ivec2 s{*sOpt};
    const glm::ivec2 g{*gOpt};
    if (s == g) {
        return std::vector<glm::ivec2>{s};
    }

    auto toIdx = [](int x, int z) noexcept -> int { return z * kDim + x; };
    auto heuristic = [&](int x, int z) noexcept -> float {
        const float dx{static_cast<float>(std::abs(x - g.x))};
        const float dz{static_cast<float>(std::abs(z - g.y))};
        return (dx + dz) + (1.4142135f - 2.0f) * std::min(dx, dz);
    };

    const int startIdx{toIdx(s.x, s.y)};
    const int goalIdx{toIdx(g.x, g.y)};

    std::vector<float> gScore(static_cast<size_t>(kDim) * kDim, std::numeric_limits<float>::infinity());
    std::vector<int> cameFrom(static_cast<size_t>(kDim) * kDim, -1);
    std::vector<uint8_t> closed(static_cast<size_t>(kDim) * kDim, 0);

    struct OpenNode {
        int idx;
        float f;
        bool operator>(const OpenNode& o) const noexcept { return f > o.f; }
    };
    std::priority_queue<OpenNode, std::vector<OpenNode>, std::greater<OpenNode>> open{};

    gScore[static_cast<size_t>(startIdx)] = 0.0f;
    open.push({startIdx, heuristic(s.x, s.y)});

    constexpr std::array<glm::ivec2, 8> kDirs{{
        {1, 0}, {-1, 0}, {0, 1}, {0, -1},
        {1, 1}, {1, -1}, {-1, 1}, {-1, -1}
    }};

    int expanded{0};
    constexpr int kMaxExpansions{4096};

    while (!open.empty() && expanded < kMaxExpansions) {
        const OpenNode cur{open.top()};
        open.pop();

        if (closed[static_cast<size_t>(cur.idx)]) {
            continue;
        }
        closed[static_cast<size_t>(cur.idx)] = 1;
        ++expanded;

        if (cur.idx == goalIdx) {
            std::vector<glm::ivec2> path{};
            int trace{goalIdx};
            while (trace != -1) {
                path.emplace_back(trace % kDim, trace / kDim);
                trace = cameFrom[static_cast<size_t>(trace)];
            }
            std::reverse(path.begin(), path.end());
            return path;
        }

        const int cx{cur.idx % kDim};
        const int cz{cur.idx / kDim};
        const float curG{gScore[static_cast<size_t>(cur.idx)]};

        for (const auto& d : kDirs) {
            const int nx{cx + d.x};
            const int nz{cz + d.y};
            if (!IsWalkable(nx, nz)) {
                continue;
            }
            // Prevent diagonal corner-cutting across blocked orthogonal neighbors.
            if (d.x != 0 && d.y != 0) {
                if (!IsWalkable(cx + d.x, cz) || !IsWalkable(cx, cz + d.y)) {
                    continue;
                }
            }
            const int nIdx{toIdx(nx, nz)};
            if (closed[static_cast<size_t>(nIdx)]) {
                continue;
            }
            const float stepScale{(d.x != 0 && d.y != 0) ? 1.4142135f : 1.0f};
            const float tentativeG{curG + stepScale * MovementCost(nx, nz)};
            if (tentativeG < gScore[static_cast<size_t>(nIdx)]) {
                gScore[static_cast<size_t>(nIdx)] = tentativeG;
                cameFrom[static_cast<size_t>(nIdx)] = cur.idx;
                open.push({nIdx, tentativeG + heuristic(nx, nz)});
            }
        }
    }

    return std::nullopt;
}

} // namespace medieval::sim
