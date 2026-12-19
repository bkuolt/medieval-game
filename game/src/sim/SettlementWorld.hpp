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

struct PlacementCheck {
    bool valid{false};
    std::string reason{};
};

class SettlementWorld {
public:
    bgl::core::Result<void> InitializeFromJson(std::string_view buildingsJson, std::string_view worldJson);
    void Step(float rawDt);

    [[nodiscard]] PlacementCheck CanPlaceBuilding(std::string_view typeId, int centerGx, int centerGz,
                                                  float rotYDeg) const;
    bgl::core::Result<uint32_t> PlaceBuilding(std::string_view typeId, int centerGx, int centerGz, float rotYDeg,
                                              bool instantBuildOverride = false);
    bgl::core::Result<uint32_t> UpgradeBuilding(uint32_t buildingId);
    bool DemolishBuilding(uint32_t buildingId);
    void SetBuildingPaused(uint32_t buildingId, bool paused);
    void AdjustBuildingWorkers(uint32_t buildingId, int delta);

    void PaintRoadLine(glm::ivec2 from, glm::ivec2 to, bool cobble);
    void AddDecoProp(std::string_view typeId, float wx, float wz, float rotYDeg, bool hasLight = false);

    [[nodiscard]] UiSnapshot BuildUiSnapshot(float fps, float frameMs, uint32_t drawCalls, uint32_t tris) const;
    [[nodiscard]] std::vector<AudioEvent> ConsumeAudioEvents();
    [[nodiscard]] std::vector<uint32_t> ConsumeCompletedBuildings();
    [[nodiscard]] std::vector<uint32_t> ConsumeDemolishedBuildings();
    [[nodiscard]] std::vector<ProductionPopupEvent> ConsumeProductionPopups();
    bool TriggerFeast();
    [[nodiscard]] bool IsFeastActive() const noexcept { return feastTimerSec_ > 0.0f; }

    [[nodiscard]] std::string SerializeJson() const;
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
    GameScreen screen{GameScreen::Title};
    uint8_t gameSpeed{1};
    WeatherKind weather{WeatherKind::Sunny};
    float timeOfDay{13.5f};
    bool instantBuild{false};
    bool followVillager{false};

    BuildToolKind tool{BuildToolKind::Select};
    std::string activeBuildTypeId{"cottage_thatch"};
    float buildRotDeg{0.0f};
    std::optional<uint32_t> selectedBuildingId{};
    std::optional<uint32_t> selectedVillagerId{};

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
