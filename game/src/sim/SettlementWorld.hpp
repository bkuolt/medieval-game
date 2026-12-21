/**
 * @file SettlementWorld.hpp
 * @brief Central platform-neutral game state facade (Init, Step, Placement, Upgrades, Save/Load, UiSnapshot).
 */
#ifndef MEDIEVAL_SIM_SETTLEMENTWORLD_HPP
#define MEDIEVAL_SIM_SETTLEMENTWORLD_HPP

#include "core/Types.hpp"
#include "sim/GameTypes.hpp"
#include "sim/NavGrid.hpp"
#include "sim/TerrainWorld.hpp"
#include "sim/WorldLoader.hpp"
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace medieval::sim {

/**
 * @brief Result of validating a building placement at a grid coordinate.
 */
struct PlacementCheck {
    bool valid{false};    ///< `true` if the building fits and resources/terrain permit placement.
    std::string reason{}; ///< Human-readable explanation when placement is rejected.
};

/**
 * @class SettlementWorld
 * @brief Central platform-neutral simulation facade managing economy, logistics, entities, quests, and save state.
 */
class SettlementWorld {
public:
    /** @brief Loads building definitions and initial world layout from JSON text. */
    bgl::core::Result<void> InitializeFromJson(std::string_view buildingsJson, std::string_view worldJson);
    /** @brief Advances simulation timers, production, villager FSMs, consumption, and quests by `rawDt` seconds. */
    void Step(float rawDt);

    /** @brief Validates terrain, footprint, bridge, and resource rules for a proposed building placement. */
    [[nodiscard]] PlacementCheck CanPlaceBuilding(std::string_view typeId, int centerGx, int centerGz,
                                                  float rotYDeg) const;
    /** @brief Deducts resources, stamps navigation/terrain AO, and spawns a building (or construction site). */
    bgl::core::Result<uint32_t> PlaceBuilding(std::string_view typeId, int centerGx, int centerGz, float rotYDeg,
                                              bool instantBuildOverride = false);
    /** @brief Upgrades an existing building to its next tier if defined and affordable. */
    bgl::core::Result<uint32_t> UpgradeBuilding(uint32_t buildingId);
    /** @brief Demolishes a building and frees its navigation footprint. */
    bool DemolishBuilding(uint32_t buildingId);
    /** @brief Pauses or resumes production on a specific building. */
    void SetBuildingPaused(uint32_t buildingId, bool paused);
    /** @brief Adds or removes assigned worker slots on a building. */
    void AdjustBuildingWorkers(uint32_t buildingId, int delta);

    /** @brief Paints a dirt or cobblestone road segment between two grid cells and updates navigation costs. */
    void PaintRoadLine(glm::ivec2 from, glm::ivec2 to, bool cobble);
    /** @brief Spawns a decorative world prop with optional warm lantern light metadata. */
    void AddDecoProp(std::string_view typeId, float wx, float wz, float rotYDeg, bool hasLight = false);

    /** @brief Produces a compact immutable HUD snapshot from the current simulation state. */
    [[nodiscard]] UiSnapshot BuildUiSnapshot(float fps, float frameMs, uint32_t drawCalls, uint32_t tris) const;
    /** @brief Drains queued spatial audio events generated since the last call. */
    [[nodiscard]] std::vector<AudioEvent> ConsumeAudioEvents();
    /** @brief Drains IDs of buildings that finished construction since the last call. */
    [[nodiscard]] std::vector<uint32_t> ConsumeCompletedBuildings();
    /** @brief Drains IDs of buildings demolished since the last call. */
    [[nodiscard]] std::vector<uint32_t> ConsumeDemolishedBuildings();
    /** @brief Drains floating production popup events generated since the last call. */
    [[nodiscard]] std::vector<ProductionPopupEvent> ConsumeProductionPopups();
    /** @brief Starts a village feast if all five food types are stocked and cooldown has elapsed. */
    bool TriggerFeast();
    /** @brief Returns `true` while a village feast morale boost is active. */
    [[nodiscard]] bool IsFeastActive() const noexcept { return feastTimerSec_ > 0.0f; }

    /** @brief Serializes the full settlement state (landscape, resources, buildings, villagers) to JSON. */
    [[nodiscard]] std::string SerializeJson() const;
    /** @brief Restores a previously serialized settlement state from JSON text. */
    bgl::core::Result<void> DeserializeJson(std::string_view jsonText);

    [[nodiscard]] TerrainWorld& GetTerrain() noexcept { return terrain_; }
    [[nodiscard]] const TerrainWorld& GetTerrain() const noexcept { return terrain_; }
    [[nodiscard]] const NavGrid& GetNavGrid() const noexcept { return navGrid_; }
    [[nodiscard]] const std::unordered_map<std::string, BuildingDef>& GetDefs() const noexcept { return defs_; }
    [[nodiscard]] const std::vector<BuildingEntity>& GetBuildings() const noexcept { return buildings_; }
    [[nodiscard]] const std::vector<VillagerEntity>& GetVillagers() const noexcept { return villagers_; }
    [[nodiscard]] const std::vector<AnimalEntity>& GetAnimals() const noexcept { return animals_; }
    [[nodiscard]] const std::vector<DecoPropEntity>& GetDecoProps() const noexcept { return decoProps_; }

    // Screen / tool state
    GameScreen screen{GameScreen::Title};                 ///< Active high-level screen (`Title` or playing).
    uint8_t gameSpeed{1};                                 ///< Simulation speed multiplier (`0` = paused).
    WeatherKind weather{WeatherKind::Sunny};              ///< Active weather preset.
    float timeOfDay{13.5f};                               ///< Diurnal clock in hours `[0, 24)`.
    bool instantBuild{false};                             ///< Skip construction-site staging when `true`.
    bool followVillager{false};                           ///< Enable over-the-shoulder villager tracking camera.

    BuildToolKind tool{BuildToolKind::Select};            ///< Currently armed player tool.
    std::string activeBuildTypeId{"cottage_thatch"};      ///< Prefab type selected for placement.
    float buildRotDeg{0.0f};                              ///< Placement rotation around Y in degrees.
    std::optional<uint32_t> selectedBuildingId{};         ///< Currently inspected building ID.
    std::optional<uint32_t> selectedVillagerId{};         ///< Currently inspected villager ID.

private:
    void SpawnVillager(VillagerRole role, const glm::vec3& pos, uint32_t homeId);
    void SpawnAnimalsAroundVillage();
    void UpdatePopulationAndConsumption(float simDt);
    void UpdateQuests();
    [[nodiscard]] bool CanAfford(const std::array<uint32_t, kItemCount>& cost) const noexcept;
    void DeductCost(const std::array<uint32_t, kItemCount>& cost);
    [[nodiscard]] glm::ivec2 ComputeRotatedFootprint(const BuildingDef& def, float rotYDeg) const noexcept;
    [[nodiscard]] glm::ivec2 ComputeEntryCell(int centerGx, int centerGz, const BuildingDef& def,
                                              float rotYDeg) const noexcept;

    TerrainWorld terrain_{};
    NavGrid navGrid_{};
    std::unordered_map<std::string, BuildingDef> defs_{};
    ResourceCounts resources_{};

    std::vector<BuildingEntity> buildings_{};
    std::vector<VillagerEntity> villagers_{};
    std::vector<AnimalEntity> animals_{};
    std::vector<DecoPropEntity> decoProps_{};

    std::vector<AudioEvent> audioEvents_{};
    std::vector<uint32_t> completedBuildingEvents_{};
    std::vector<uint32_t> demolishedBuildingEvents_{};
    std::vector<ProductionPopupEvent> popupEvents_{};

    uint32_t nextEntityId_{1};
    uint32_t popCap_{4};
    float happiness01_{0.85f};
    float consumptionTimer_{0.0f};
    float feastTimerSec_{0.0f};
    float feastCooldownSec_{0.0f};
    uint64_t uiStateVersion_{1};
    float uiSyncAccum_{0.0f};
    uint32_t breadProducedTotal_{0};
    uint32_t toolsProducedTotal_{0};
    std::array<QuestInfo, 4> quests_{};
};

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_SETTLEMENTWORLD_HPP
