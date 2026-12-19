/**
 * @file Logistics.hpp
 * @brief 5-state villager carrier FSM with pre-reservations, A* pathing, and ambient animal wandering.
 */
#ifndef MEDIEVAL_SIM_LOGISTICS_HPP
#define MEDIEVAL_SIM_LOGISTICS_HPP

#include "sim/GameTypes.hpp"
#include "sim/NavGrid.hpp"
#include "sim/TerrainWorld.hpp"
#include <unordered_map>
#include <vector>

namespace medieval::sim {

class Logistics {
public:
    static void Step(float simDt,
                     std::vector<VillagerEntity>& villagers,
                     std::vector<AnimalEntity>& animals,
                     std::vector<BuildingEntity>& buildings,
                     const std::unordered_map<std::string, BuildingDef>& defs,
                     const NavGrid& navGrid,
                     const TerrainWorld& terrain);

    static void ReleaseReservationsForBuilding(uint32_t buildingId,
                                               std::vector<VillagerEntity>& villagers,
                                               std::vector<BuildingEntity>& buildings);
};

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_LOGISTICS_HPP
