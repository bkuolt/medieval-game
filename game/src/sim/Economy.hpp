/**
 * @file Economy.hpp
 * @brief Production chains, construction-site progression, happiness aura, and resource aggregation.
 */
#ifndef MEDIEVAL_SIM_ECONOMY_HPP
#define MEDIEVAL_SIM_ECONOMY_HPP

#include "sim/GameTypes.hpp"
#include <unordered_map>
#include <vector>

namespace medieval::sim {

class Economy {
public:
    static constexpr uint32_t kMaxPerGood = 8;

    static void Step(float simDt, std::vector<BuildingEntity>& buildings,
                     const std::unordered_map<std::string, BuildingDef>& defs, ResourceCounts& globalResources,
                     float happiness01, bool hasToolsBonus, std::vector<uint32_t>& outCompletedBuildingIds,
                     std::vector<AudioEvent>& outAudio, std::vector<ProductionPopupEvent>& outPopups,
                     uint32_t& outBreadProducedTotal, uint32_t& outToolsProducedTotal);

    [[nodiscard]] static uint32_t CountFoodVarieties(const ResourceCounts& resources) noexcept;

    [[nodiscard]] static float ComputeHappiness(const std::vector<BuildingEntity>& buildings,
                                                const std::unordered_map<std::string, BuildingDef>& defs,
                                                const ResourceCounts& resources) noexcept;
};

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_ECONOMY_HPP
