/**
 * @file GameTypes.hpp
 * @brief Platform-neutral shared simulation, economy, logistics, UI, and audio contracts for medieval::sim.
 */
#ifndef MEDIEVAL_SIM_GAMETYPES_HPP
#define MEDIEVAL_SIM_GAMETYPES_HPP

#include "core/Types.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace medieval::sim {

enum class ItemKind : uint8_t {
    Logs = 0,
    Planks,
    RawStone,
    CutStone,
    IronOre,
    Coal,
    Tools,
    Wheat,
    Flour,
    Bread,
    Apples,
    Vegetables,
    Cheese,
    Fish,
    Count
};
constexpr size_t kItemCount = static_cast<size_t>(ItemKind::Count);

[[nodiscard]] std::optional<ItemKind> ItemKindFromString(std::string_view id) noexcept;
[[nodiscard]] std::string_view ItemKindToString(ItemKind kind) noexcept;
[[nodiscard]] std::string_view ItemDisplayName(ItemKind kind) noexcept;
[[nodiscard]] std::string_view CarryPropForItem(ItemKind kind) noexcept;

enum class BuildingCategory : uint8_t { Housing = 0, Food, Industry, Infra };
enum class BuildingPhase : uint8_t { Constructing = 0, Active };
enum class VillagerRole : uint8_t { General = 0, Builder, Baker, Farmer };
enum class VillagerState : uint8_t { Idle = 0, WalkToPickup, PickUp, WalkToDropoff, DropOff };
enum class AnimalKind : uint8_t { Chicken = 0, Sheep, Pig };
enum class GameScreen : uint8_t { Title = 0, Playing, Paused };
enum class WeatherKind : uint8_t { Sunny = 0, Rain };

enum class BuildToolKind : uint8_t {
    Select = 0,
    Building,
    RoadDirt,
    RoadCobble,
    Fence,
    StoneWall,
    SculptRaise,
    SculptLower,
    SculptFlatten,
    Demolish
};

struct RecipeDef {
    std::array<uint32_t, kItemCount> inputs{};
    std::array<uint32_t, kItemCount> outputs{};
    float durationSec{0.0f};
    bool hasRecipe{false};
};

struct BuildingDef {
    std::string id{};
    std::string displayName{};
    BuildingCategory category{BuildingCategory::Housing};
    std::string modelId{};
    glm::ivec2 footprint{2, 2};
    glm::ivec2 entryOffset{0, -2};
    float selectionRadius{4.0f};
    std::array<uint32_t, kItemCount> buildCost{};
    float buildDurationSec{3.5f};
    uint32_t workersRequired{0};
    uint32_t populationBonus{0};
    float happinessAura{0.0f};
    float auraRadius{0.0f};
    std::string upgradeTo{};
    std::array<uint32_t, kItemCount> upgradeCost{};
    bool waterAdjacent{false};
    bool quarryZone{false};
    bool bridgePlacement{false};
    std::string rotatingNode{};
    glm::vec3 localAabbHalf{1.5f, 1.5f, 1.5f};
    RecipeDef recipe{};
};

struct BuildingEntity {
    uint32_t id{0};
    std::string typeId{};
    std::string displayName{};
    glm::ivec2 gridPos{0, 0};
    glm::ivec2 footprint{2, 2};
    glm::ivec2 entryCell{0, 0};
    float rotYRad{0.0f};
    float selectionRadius{4.0f};
    bgl::core::AABB worldAabb{};
    BuildingPhase phase{BuildingPhase::Active};
    bool paused{false};

    std::array<uint32_t, kItemCount> inputs{};
    std::array<uint32_t, kItemCount> outputs{};
    std::array<uint32_t, kItemCount> reservedInputs{};
    std::array<uint32_t, kItemCount> reservedOutputs{};

    float progressSec{0.0f};
    float durationSec{0.0f};
    float buildProgressSec{0.0f};
    float buildDurationSec{3.5f};
    float bounceTimer{0.0f}; ///< > 0 during scale-bounce reveal after construction.

    uint32_t workersAssigned{0};
    uint32_t workersRequired{0};
    std::string rotatingNodeName{};
    bool missingRoadWarning{false};
    bool missingInputWarning{false};
    bool storageFullWarning{false};
};

struct VillagerEntity {
    uint32_t id{0};
    VillagerRole role{VillagerRole::General};
    uint32_t homeBuildingId{0};
    VillagerState state{VillagerState::Idle};
    glm::vec3 position{0.0f};
    float yawRad{0.0f};
    std::vector<glm::ivec2> path{};
    size_t pathIndex{0};
    float speedMps{2.6f};
    float waitTimer{0.0f};

    uint32_t sourceBuildingId{0};
    uint32_t targetBuildingId{0};
    ItemKind item{ItemKind::Logs};
    bool carryingVisual{false};
    bool isBuildDelivery{false};
    bool workingAtSlot{false};
    std::string carryPropId{};
};

struct AnimalEntity {
    uint32_t id{0};
    AnimalKind kind{AnimalKind::Chicken};
    glm::vec3 anchorPos{0.0f};
    glm::vec3 position{0.0f};
    glm::vec3 targetPos{0.0f};
    float yawRad{0.0f};
    float waitTimer{0.0f};
    bool moving{false};
};

struct DecoPropEntity {
    uint32_t id{0};
    std::string typeId{};
    glm::vec3 position{0.0f};
    float rotYRad{0.0f};
    bool hasLight{false};
};

struct QuestInfo {
    std::string title{};
    std::string detail{};
    bool completed{false};
};

struct WorldWarningBadge {
    uint32_t buildingId{0};
    glm::vec3 worldPos{0.0f};
    std::string label{};
};

struct ResourceCounts {
    std::array<uint32_t, kItemCount> totals{};
    [[nodiscard]] uint32_t Get(ItemKind k) const noexcept { return totals[static_cast<size_t>(k)]; }
};

struct SelectedBuildingInfo {
    uint32_t entityId{0};
    std::string typeId{};
    std::string displayName{};
    BuildingPhase phase{BuildingPhase::Active};
    bool paused{false};
    float progress01{0.0f};
    std::array<uint32_t, kItemCount> inputs{};
    std::array<uint32_t, kItemCount> outputs{};
    uint32_t workersAssigned{0};
    uint32_t workersRequired{0};
    std::string upgradeTo{};
    bool canAffordUpgrade{false};
};

struct SelectedVillagerInfo {
    uint32_t entityId{0};
    VillagerRole role{VillagerRole::General};
    VillagerState state{VillagerState::Idle};
    ItemKind item{ItemKind::Logs};
    bool carrying{false};
    std::string targetName{};
};

struct AudioEvent {
    enum class Kind : uint8_t { PlaySfx3D = 0, StopSfx, SetWeatherAudio };
    Kind kind{Kind::PlaySfx3D};
    std::string soundId{};
    glm::vec3 worldPos{0.0f};
    float volume{1.0f};
    bool loop{false};
};

struct ProductionPopupEvent {
    glm::vec3 worldPos{0.0f};
    ItemKind item{ItemKind::Bread};
    uint32_t amount{1};
};

struct UiSnapshot {
    GameScreen screen{GameScreen::Title};
    uint8_t gameSpeed{1};
    WeatherKind weather{WeatherKind::Sunny};
    float timeOfDay{13.5f};
    bool instantBuild{false};
    bool followVillager{false};

    uint32_t popTotal{0};
    uint32_t popIdle{0};
    uint32_t popCap{0};
    float happiness01{0.80f};
    uint32_t foodVarietyCount{0};
    bool feastActive{false};
    float feastTimerSec{0.0f};
    float feastCooldownSec{0.0f};
    uint64_t uiStateVersion{0};
    ResourceCounts resources{};

    BuildToolKind tool{BuildToolKind::Select};
    std::string buildTypeId{};
    bool placementValid{false};
    std::string placementReason{};

    std::optional<SelectedBuildingInfo> selectedBuilding{};
    std::optional<SelectedVillagerInfo> selectedVillager{};
    std::vector<QuestInfo> quests{};
    std::vector<WorldWarningBadge> warnings{};

    float fps{0.0f};
    float frameMs{0.0f};
    uint32_t drawCalls{0};
    uint32_t triangles{0};
    uint32_t culledPrimitives{0};
    std::array<uint32_t, 4> lodCounts{};
    uint32_t villagerCount{0};
    uint32_t animalCount{0};
};

/**
 * @struct RtsInputState
 * @brief Platform-agnostic RTS camera and pointer input snapshot populated per frame.
 */
struct RtsInputState {
    glm::vec2 moveAxes{0.0f, 0.0f};
    float rotateAxis{0.0f};
    bool fastPan{false};
    glm::vec2 mouseScreenPx{0.0f, 0.0f};
    glm::vec2 mouseNdc{0.0f, 0.0f};
    glm::vec2 mouseDeltaPx{0.0f, 0.0f};
    float wheelDelta{0.0f};
    bool lmbDown{false};
    bool rmbDown{false};
    bool mmbDown{false};
    bool lmbClicked{false};
    bool rmbClicked{false};
    bool rotateBuildingPressed{false};
    bool buildMenuPressed{false};
    bool debugPressed{false};
    bool pausePressed{false};
    bool escapePressed{false};
};

[[nodiscard]] bool IsShortClick(float dragDistancePx, float thresholdPx = 5.0f) noexcept;

} // namespace medieval::sim

#endif // MEDIEVAL_SIM_GAMETYPES_HPP
