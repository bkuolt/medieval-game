/**
 * @file SettlementWorld.cpp
 * @brief Implementation of SettlementWorld orchestration, construction, upgrades, quests, and Save/Load.
 */
#include "sim/SettlementWorld.hpp"
#include "sim/Economy.hpp"
#include "sim/Logistics.hpp"
#include <algorithm>
#include <cmath>
#include <format>
#include <nlohmann/json.hpp>

namespace medieval::sim {

bgl::core::Result<void> SettlementWorld::InitializeFromJson(std::string_view buildingsJson,
                                                            std::string_view worldJson) {
    auto parsedDefs{WorldLoader::ParseBuildingsJson(buildingsJson)};
    if (!parsedDefs) {
        return std::unexpected(parsedDefs.error());
    }
    auto parsedWorld{WorldLoader::ParseWorldJson(worldJson)};
    if (!parsedWorld) {
        return std::unexpected(parsedWorld.error());
    }

    defs_ = std::move(*parsedDefs);
    terrain_.Initialize();
    navGrid_.InitFromTerrain(terrain_);
    buildings_.clear();
    villagers_.clear();
    animals_.clear();
    decoProps_.clear();
    audioEvents_.clear();
    completedBuildingEvents_.clear();
    demolishedBuildingEvents_.clear();
    nextEntityId_ = 1;
    breadProducedTotal_ = 0;
    toolsProducedTotal_ = 0;
    resources_.totals = parsedWorld->startingResources;

    for (const auto& r : parsedWorld->roads) {
        PaintRoadLine(r.from + glm::ivec2{NavGrid::kHalf, NavGrid::kHalf},
                      r.to + glm::ivec2{NavGrid::kHalf, NavGrid::kHalf}, r.cobble);
    }

    for (const auto& b : parsedWorld->buildings) {
        const int gx{b.gridX + NavGrid::kHalf};
        const int gz{b.gridZ + NavGrid::kHalf};
        auto placed{PlaceBuilding(b.typeId, gx, gz, b.rotYDeg, true)};
        if (placed) {
            // Seed starter buildings with initial input buffers so village comes alive immediately
            for (auto& ent : buildings_) {
                if (ent.id == *placed) {
                    if (ent.typeId == "bakery") {
                        ent.inputs[static_cast<size_t>(ItemKind::Flour)] = 3;
                        ent.inputs[static_cast<size_t>(ItemKind::Logs)] = 3;
                        ent.outputs[static_cast<size_t>(ItemKind::Bread)] = 2;
                    } else if (ent.typeId == "windmill") {
                        ent.inputs[static_cast<size_t>(ItemKind::Wheat)] = 4;
                        ent.outputs[static_cast<size_t>(ItemKind::Flour)] = 2;
                    } else if (ent.typeId == "watermill") {
                        ent.inputs[static_cast<size_t>(ItemKind::Logs)] = 3;
                        ent.outputs[static_cast<size_t>(ItemKind::Planks)] = 2;
                    } else if (ent.typeId == "stonemason") {
                        ent.inputs[static_cast<size_t>(ItemKind::RawStone)] = 3;
                        ent.outputs[static_cast<size_t>(ItemKind::CutStone)] = 2;
                    } else if (ent.typeId == "blacksmith") {
                        ent.inputs[static_cast<size_t>(ItemKind::IronOre)] = 2;
                        ent.inputs[static_cast<size_t>(ItemKind::Coal)] = 2;
                    } else if (ent.typeId == "charcoal_kiln") {
                        ent.inputs[static_cast<size_t>(ItemKind::Logs)] = 4;
                        ent.outputs[static_cast<size_t>(ItemKind::Coal)] = 2;
                    } else if (ent.typeId == "tavern") {
                        ent.inputs[static_cast<size_t>(ItemKind::Bread)] = 2;
                        ent.inputs[static_cast<size_t>(ItemKind::Apples)] = 2;
                    }
                    break;
                }
            }
        }
    }

    for (const auto& p : parsedWorld->props) {
        AddDecoProp(p.typeId, p.x, p.z, p.rotYDeg, p.typeId == "lantern_post");
    }

    // Spawn 10 starter villagers across all roles for a lively village from frame 1
    SpawnVillager(VillagerRole::Baker, {1.5f, terrain_.HeightAt(1.5f, 3.5f), 3.5f}, 0);
    SpawnVillager(VillagerRole::Baker, {5.0f, terrain_.HeightAt(5.0f, -6.5f), -6.5f}, 0);
    SpawnVillager(VillagerRole::Builder, {-8.0f, terrain_.HeightAt(-8.0f, 3.0f), 3.0f}, 0);
    SpawnVillager(VillagerRole::Builder, {-20.0f, terrain_.HeightAt(-20.0f, -15.0f), -15.0f}, 0);
    SpawnVillager(VillagerRole::Farmer, {-14.0f, terrain_.HeightAt(-14.0f, -8.0f), -8.0f}, 0);
    SpawnVillager(VillagerRole::Farmer, {-17.0f, terrain_.HeightAt(-17.0f, -14.0f), -14.0f}, 0);
    SpawnVillager(VillagerRole::General, {6.0f, terrain_.HeightAt(6.0f, -2.0f), -2.0f}, 0);
    SpawnVillager(VillagerRole::General, {9.0f, terrain_.HeightAt(9.0f, 9.0f), 9.0f}, 0);
    SpawnVillager(VillagerRole::General, {0.0f, terrain_.HeightAt(0.0f, 15.0f), 15.0f}, 0);
    SpawnVillager(VillagerRole::Farmer, {15.0f, terrain_.HeightAt(15.0f, -7.0f), -7.0f}, 0);

    SpawnAnimalsAroundVillage();
    UpdateQuests();
    return {};
}

void SettlementWorld::SpawnVillager(VillagerRole role, const glm::vec3& pos, uint32_t homeId) {
    VillagerEntity v{};
    v.id = nextEntityId_++;
    v.role = role;
    v.homeBuildingId = homeId;
    v.position = pos;
    v.waitTimer = 0.2f * static_cast<float>(villagers_.size() % 4);
    villagers_.push_back(std::move(v));
}

void SettlementWorld::SpawnAnimalsAroundVillage() {
    constexpr std::array<glm::vec2, 10> chickenAnchors{{{-10.0f, 6.0f},
                                                        {2.5f, 4.5f},
                                                        {-16.0f, -11.0f},
                                                        {9.0f, -6.0f},
                                                        {-4.0f, 5.0f},
                                                        {4.5f, -3.5f},
                                                        {13.5f, 0.5f},
                                                        {-8.0f, -11.0f},
                                                        {1.5f, 26.5f},
                                                        {-14.0f, 3.5f}}};
    for (const auto& a : chickenAnchors) {
        AnimalEntity e{};
        e.id = nextEntityId_++;
        e.kind = AnimalKind::Chicken;
        e.anchorPos = {a.x, terrain_.HeightAt(a.x, a.y), a.y};
        e.position = e.anchorPos;
        e.waitTimer = 0.5f * static_cast<float>(animals_.size() % 3);
        animals_.push_back(e);
    }

    constexpr std::array<glm::vec2, 8> sheepAnchors{{{-26.0f, 6.0f},
                                                     {24.0f, 4.0f},
                                                     {-8.0f, -28.0f},
                                                     {18.0f, -24.0f},
                                                     {-18.0f, 28.0f},
                                                     {14.0f, 26.0f},
                                                     {28.0f, -14.0f},
                                                     {-32.0f, -8.0f}}};
    for (const auto& a : sheepAnchors) {
        AnimalEntity e{};
        e.id = nextEntityId_++;
        e.kind = AnimalKind::Sheep;
        e.anchorPos = {a.x, terrain_.HeightAt(a.x, a.y), a.y};
        e.position = e.anchorPos;
        e.waitTimer = 1.0f * static_cast<float>(animals_.size() % 4);
        animals_.push_back(e);
    }

    constexpr std::array<glm::vec2, 5> pigAnchors{
        {{21.0f, -14.0f}, {-21.0f, 12.0f}, {11.0f, 22.0f}, {-12.0f, -20.0f}, {26.0f, 12.0f}}};
    for (const auto& a : pigAnchors) {
        AnimalEntity e{};
        e.id = nextEntityId_++;
        e.kind = AnimalKind::Pig;
        e.anchorPos = {a.x, terrain_.HeightAt(a.x, a.y), a.y};
        e.position = e.anchorPos;
        e.waitTimer = 0.8f * static_cast<float>(animals_.size() % 4);
        animals_.push_back(e);
    }
}

glm::ivec2 SettlementWorld::ComputeRotatedFootprint(const BuildingDef& def, float rotYDeg) const noexcept {
    const int steps{static_cast<int>(std::llround(rotYDeg / 90.0f)) & 3};
    return (steps == 1 || steps == 3) ? glm::ivec2{def.footprint.y, def.footprint.x} : def.footprint;
}

glm::ivec2 SettlementWorld::ComputeEntryCell(int centerGx, int centerGz, const BuildingDef& def,
                                             float rotYDeg) const noexcept {
    const float rad{glm::radians(rotYDeg)};
    const float c{std::cos(rad)};
    const float s{std::sin(rad)};
    const int ox{static_cast<int>(std::llround(float(def.entryOffset.x) * c + float(def.entryOffset.y) * s))};
    const int oz{static_cast<int>(std::llround(-float(def.entryOffset.x) * s + float(def.entryOffset.y) * c))};
    return {std::clamp(centerGx + ox, 0, NavGrid::kDim - 1), std::clamp(centerGz + oz, 0, NavGrid::kDim - 1)};
}

bool SettlementWorld::CanAfford(const std::array<uint32_t, kItemCount>& cost) const noexcept {
    for (size_t i{0}; i < kItemCount; ++i) {
        if (resources_.totals[i] < cost[i]) {
            return false;
        }
    }
    return true;
}

void SettlementWorld::DeductCost(const std::array<uint32_t, kItemCount>& cost) {
    for (size_t i{0}; i < kItemCount; ++i) {
        resources_.totals[i] = (resources_.totals[i] >= cost[i]) ? (resources_.totals[i] - cost[i]) : 0u;
    }
}

PlacementCheck SettlementWorld::CanPlaceBuilding(std::string_view typeId, int centerGx, int centerGz,
                                                 float rotYDeg) const {
    const auto it{defs_.find(std::string{typeId})};
    if (it == defs_.end()) {
        return {false, "Unbekannter Gebäudetyp"};
    }
    const BuildingDef& def{it->second};
    if (!CanAfford(def.buildCost)) {
        return {false, "Zu wenig Baumaterial"};
    }

    const glm::ivec2 fp{ComputeRotatedFootprint(def, rotYDeg)};
    if (!navGrid_.CanPlaceFootprint(centerGx, centerGz, fp.x, fp.y, def.bridgePlacement)) {
        return {false, def.bridgePlacement ? "Brücke muss über Wasser liegen" : "Bauplatz blockiert oder zu steil"};
    }

    const glm::vec2 wc{NavGrid::GridToWorldCenter({centerGx, centerGz})};
    if (def.waterAdjacent) {
        const float distRiver{std::abs(wc.y - RiverCenterZ(wc.x))};
        if (distRiver > 10.5f) {
            return {false, "Muss nahe am Bach gebaut werden"};
        }
    }
    if (def.quarryZone) {
        if (wc.x > -28.0f || wc.x < -82.0f || wc.y > -18.0f || wc.y < -72.0f) {
            return {false, "Nur am NW-Steinbruchhang baubar"};
        }
    }

    return {true, ""};
}

bgl::core::Result<uint32_t> SettlementWorld::PlaceBuilding(std::string_view typeId, int centerGx, int centerGz,
                                                           float rotYDeg, bool instantBuildOverride) {
    const auto check{CanPlaceBuilding(typeId, centerGx, centerGz, rotYDeg)};
    if (!check.valid && !instantBuildOverride) {
        return std::unexpected(check.reason);
    }

    const auto it{defs_.find(std::string{typeId})};
    if (it == defs_.end()) {
        return std::unexpected("Unknown building type");
    }
    const BuildingDef& def{it->second};

    if (!instantBuildOverride) {
        DeductCost(def.buildCost);
    }

    const glm::ivec2 fp{ComputeRotatedFootprint(def, rotYDeg)};
    const glm::ivec2 entry{ComputeEntryCell(centerGx, centerGz, def, rotYDeg)};
    navGrid_.SetBuildingFootprint(centerGx, centerGz, fp.x, fp.y, entry, def.bridgePlacement);

    const glm::vec2 wc{NavGrid::GridToWorldCenter({centerGx, centerGz})};
    const float wy{def.bridgePlacement ? TerrainWorld::kWaterLevel + 0.05f : terrain_.HeightAt(wc.x, wc.y)};

    if (!def.bridgePlacement) {
        terrain_.FlattenFootprint(centerGx, centerGz, fp.x / 2 + 1, fp.y / 2 + 1);
        terrain_.PaintRect(centerGx - fp.x / 2, centerGz - fp.y / 2, centerGx + fp.x / 2, centerGz + fp.y / 2, 35, 175,
                           45, 0);
        terrain_.BakeContactAoBox(wc.x, wc.y, static_cast<float>(fp.x) * 0.5f + 0.45f,
                                  static_cast<float>(fp.y) * 0.5f + 0.45f, 0.30f);
    }

    BuildingEntity ent{};
    ent.id = nextEntityId_++;
    ent.typeId = def.id;
    ent.displayName = def.displayName;
    ent.gridPos = {centerGx, centerGz};
    ent.footprint = fp;
    ent.entryCell = entry;
    ent.rotYRad = glm::radians(rotYDeg);
    ent.selectionRadius = def.selectionRadius;
    ent.worldAabb = {
        .minBound = {wc.x - def.localAabbHalf.x, wy, wc.y - def.localAabbHalf.z},
        .maxBound = {wc.x + def.localAabbHalf.x, wy + def.localAabbHalf.y * 2.0f, wc.y + def.localAabbHalf.z},
    };
    ent.phase = (instantBuildOverride || instantBuild) ? BuildingPhase::Active : BuildingPhase::Constructing;
    ent.durationSec = def.recipe.durationSec;
    ent.buildDurationSec = def.buildDurationSec;
    ent.workersRequired = def.workersRequired;
    ent.workersAssigned = def.workersRequired;
    ent.rotatingNodeName = def.rotatingNode;
    if (ent.phase == BuildingPhase::Constructing) {
        // Pre-seed instant-construction materials when instantBuild isn't active; logistics will deliver buildCost
        ent.bounceTimer = 0.0f;
    } else {
        ent.bounceTimer = instantBuildOverride ? 0.0f : 0.35f;
    }

    buildings_.push_back(ent);

    if (!instantBuildOverride) {
        audioEvents_.push_back({AudioEvent::Kind::PlaySfx3D, "build_place", {wc.x, wy, wc.y}, 0.85f, false});
    }
    return ent.id;
}

bgl::core::Result<uint32_t> SettlementWorld::UpgradeBuilding(uint32_t buildingId) {
    for (auto& b : buildings_) {
        if (b.id != buildingId) {
            continue;
        }
        const auto it{defs_.find(b.typeId)};
        if (it == defs_.end() || it->second.upgradeTo.empty()) {
            return std::unexpected("Kein Ausbau verfügbar");
        }
        const auto& upCost{it->second.upgradeCost};
        if (!CanAfford(upCost)) {
            return std::unexpected("Zu wenig Material für Ausbau");
        }
        const auto nextIt{defs_.find(it->second.upgradeTo)};
        if (nextIt == defs_.end()) {
            return std::unexpected("Ziel-Ausbaustufe fehlt");
        }
        DeductCost(upCost);
        b.typeId = nextIt->second.id;
        b.displayName = nextIt->second.displayName;
        b.bounceTimer = 0.35f;
        audioEvents_.push_back({AudioEvent::Kind::PlaySfx3D, "upgrade", b.worldAabb.Center(), 0.9f, false});
        completedBuildingEvents_.push_back(b.id);
        return b.id;
    }
    return std::unexpected("Gebäude nicht gefunden");
}

bool SettlementWorld::DemolishBuilding(uint32_t buildingId) {
    for (size_t i{0}; i < buildings_.size(); ++i) {
        if (buildings_[i].id != buildingId) {
            continue;
        }
        const auto b{buildings_[i]};
        Logistics::ReleaseReservationsForBuilding(buildingId, villagers_, buildings_);
        navGrid_.ClearBuildingFootprint(b.gridPos.x, b.gridPos.y, b.footprint.x, b.footprint.y, terrain_);
        if (const auto it{defs_.find(b.typeId)}; it != defs_.end()) {
            for (size_t k{0}; k < kItemCount; ++k) {
                resources_.totals[k] += it->second.buildCost[k] / 2u;
            }
        }
        if (selectedBuildingId == buildingId) {
            selectedBuildingId.reset();
        }
        demolishedBuildingEvents_.push_back(buildingId);
        buildings_.erase(buildings_.begin() + static_cast<ptrdiff_t>(i));
        return true;
    }
    return false;
}

void SettlementWorld::SetBuildingPaused(uint32_t buildingId, bool paused) {
    for (auto& b : buildings_) {
        if (b.id == buildingId) {
            b.paused = paused;
            return;
        }
    }
}

void SettlementWorld::AdjustBuildingWorkers(uint32_t buildingId, int delta) {
    for (auto& b : buildings_) {
        if (b.id == buildingId) {
            const int next{
                std::clamp(static_cast<int>(b.workersAssigned) + delta, 0, static_cast<int>(b.workersRequired))};
            b.workersAssigned = static_cast<uint32_t>(next);
            return;
        }
    }
}

void SettlementWorld::PaintRoadLine(glm::ivec2 from, glm::ivec2 to, bool cobble) {
    int x0{std::clamp(from.x, 0, NavGrid::kDim - 1)};
    int y0{std::clamp(from.y, 0, NavGrid::kDim - 1)};
    const int x1{std::clamp(to.x, 0, NavGrid::kDim - 1)};
    const int y1{std::clamp(to.y, 0, NavGrid::kDim - 1)};
    terrain_.CarveRoadRamp(x0, y0, x1, y1, 2.2f);

    const int dx{std::abs(x1 - x0)};
    const int dy{-std::abs(y1 - y0)};
    const int sx{(x0 < x1) ? 1 : -1};
    const int sy{(y0 < y1) ? 1 : -1};
    int err{dx + dy};

    while (true) {
        const CellKind cur{navGrid_.GetCell(x0, y0)};
        if (cur == CellKind::Grass || cur == CellKind::RoadDirt || cur == CellKind::RoadCobble) {
            navGrid_.SetCell(x0, y0, cobble ? CellKind::RoadCobble : CellKind::RoadDirt);
            terrain_.PaintRoad(x0, y0, 1, cobble);
        }
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int e2{2 * err};
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void SettlementWorld::AddDecoProp(std::string_view typeId, float wx, float wz, float rotYDeg, bool hasLight) {
    DecoPropEntity p{};
    p.id = nextEntityId_++;
    p.typeId = std::string{typeId};
    p.position = {wx, terrain_.HeightAt(wx, wz), wz};
    p.rotYRad = glm::radians(rotYDeg);
    p.hasLight = hasLight;
    decoProps_.push_back(std::move(p));
}

void SettlementWorld::UpdatePopulationAndConsumption(float simDt) {
    uint32_t cap{4};
    for (const auto& b : buildings_) {
        if (b.phase != BuildingPhase::Active) {
            continue;
        }
        if (const auto it{defs_.find(b.typeId)}; it != defs_.end()) {
            cap += it->second.populationBonus;
        }
    }
    popCap_ = cap;

    consumptionTimer_ += simDt;
    if (consumptionTimer_ >= 25.0f) {
        consumptionTimer_ -= 25.0f;
        for (ItemKind k : {ItemKind::Bread, ItemKind::Apples, ItemKind::Vegetables, ItemKind::Cheese, ItemKind::Fish}) {
            if (resources_.totals[static_cast<size_t>(k)] > 0) {
                resources_.totals[static_cast<size_t>(k)] -= 1;
            }
        }
        if (villagers_.size() < popCap_ && happiness01_ >= 0.65f) {
            const VillagerRole nextRole{static_cast<VillagerRole>(villagers_.size() % 4)};
            SpawnVillager(nextRole, {0.0f, terrain_.HeightAt(0.0f, 3.0f), 3.0f}, 0);
        }
        ++uiStateVersion_;
    }

    happiness01_ = Economy::ComputeHappiness(buildings_, defs_, resources_);
    if (feastTimerSec_ > 0.0f) {
        happiness01_ = std::min(1.0f, happiness01_ + 0.25f);
    }
}

void SettlementWorld::UpdateQuests() {
    bool hasBridge{false};
    bool hasQuarry{false};
    bool hasStonemason{false};
    bool hasKiln{false};
    bool hasBlacksmith{false};
    bool hasTavern{false};
    bool hasWell{false};
    bool hasManorOrTiles{false};
    uint32_t tileCottages{0};

    for (const auto& b : buildings_) {
        if (b.phase != BuildingPhase::Active)
            continue;
        if (b.typeId == "wooden_bridge" || b.typeId == "stone_bridge")
            hasBridge = true;
        if (b.typeId == "quarry")
            hasQuarry = true;
        if (b.typeId == "stonemason")
            hasStonemason = true;
        if (b.typeId == "charcoal_kiln")
            hasKiln = true;
        if (b.typeId == "blacksmith")
            hasBlacksmith = true;
        if (b.typeId == "tavern")
            hasTavern = true;
        if (b.typeId == "village_well")
            hasWell = true;
        if (b.typeId == "manor_house")
            hasManorOrTiles = true;
        if (b.typeId == "cottage_tile")
            ++tileCottages;
    }
    if (tileCottages >= 2)
        hasManorOrTiles = true;

    quests_[0] = {"1. Brückenschlag & Stein", "Brücke, Steinbruch & Steinmetz",
                  hasBridge && hasQuarry && hasStonemason};
    quests_[1] = {"2. Täglich Brot", std::format("Brot gebacken: {}/10", std::min(10u, breadProducedTotal_)),
                  breadProducedTotal_ >= 10};
    quests_[2] = {"3. Eisen & Glut",
                  std::format("Köhler + Schmiede ({}/4 Werkzeug)", std::min(4u, toolsProducedTotal_)),
                  hasKiln && hasBlacksmith && toolsProducedTotal_ >= 4};
    quests_[3] = {"4. Blühende Stadt", "Vogthaus/2×Ziegel, Taverne & Brunnen",
                  hasManorOrTiles && hasTavern && hasWell && happiness01_ >= 0.80f};
}

void SettlementWorld::Step(float rawDt) {
    if (screen == GameScreen::Paused || gameSpeed == 0) {
        return;
    }
    const float simDt{rawDt * static_cast<float>(gameSpeed)};

    if (feastTimerSec_ > 0.0f) {
        feastTimerSec_ = std::max(0.0f, feastTimerSec_ - simDt);
    }
    if (feastCooldownSec_ > 0.0f) {
        feastCooldownSec_ = std::max(0.0f, feastCooldownSec_ - simDt);
    }

    const bool hasTools{resources_.Get(ItemKind::Tools) > 0};
    const size_t prevPopups{popupEvents_.size()};
    const size_t prevComp{completedBuildingEvents_.size()};
    Economy::Step(simDt, buildings_, defs_, resources_, happiness01_, hasTools, completedBuildingEvents_, audioEvents_,
                  popupEvents_, breadProducedTotal_, toolsProducedTotal_);
    Logistics::Step(simDt, villagers_, animals_, buildings_, defs_, navGrid_, terrain_, timeOfDay);
    UpdatePopulationAndConsumption(simDt);
    UpdateQuests();

    uiSyncAccum_ += rawDt;
    if (popupEvents_.size() != prevPopups || completedBuildingEvents_.size() != prevComp || uiSyncAccum_ >= 0.25f) {
        uiSyncAccum_ = 0.0f;
        ++uiStateVersion_;
    }
}

bool SettlementWorld::TriggerFeast() {
    if (feastTimerSec_ > 0.0f || feastCooldownSec_ > 0.0f) {
        return false;
    }
    if (Economy::CountFoodVarieties(resources_) < 5u) {
        return false;
    }
    for (ItemKind k : {ItemKind::Bread, ItemKind::Apples, ItemKind::Vegetables, ItemKind::Cheese, ItemKind::Fish}) {
        resources_.totals[static_cast<size_t>(k)] -= 1;
    }
    feastTimerSec_ = 20.0f;
    feastCooldownSec_ = 45.0f;
    ++uiStateVersion_;
    audioEvents_.push_back(AudioEvent{
        .kind = AudioEvent::Kind::PlaySfx3D,
        .soundId = "feast_bell",
        .worldPos = {0.0f, terrain_.HeightAt(0.0f, 0.0f) + 2.0f, 0.0f},
        .volume = 0.9f,
        .loop = false,
    });
    return true;
}

UiSnapshot SettlementWorld::BuildUiSnapshot(float fps, float frameMs, uint32_t drawCalls, uint32_t tris) const {
    UiSnapshot snap{};
    snap.screen = screen;
    snap.gameSpeed = gameSpeed;
    snap.weather = weather;
    snap.timeOfDay = timeOfDay;
    snap.instantBuild = instantBuild;
    snap.followVillager = followVillager;
    snap.popTotal = static_cast<uint32_t>(villagers_.size());
    snap.popCap = popCap_;
    snap.happiness01 = happiness01_;
    snap.foodVarietyCount = Economy::CountFoodVarieties(resources_);
    snap.feastActive = feastTimerSec_ > 0.0f;
    snap.feastTimerSec = feastTimerSec_;
    snap.feastCooldownSec = feastCooldownSec_;
    snap.uiStateVersion = uiStateVersion_;
    snap.resources = resources_;
    snap.tool = tool;
    snap.buildTypeId = activeBuildTypeId;
    snap.fps = fps;
    snap.frameMs = frameMs;
    snap.drawCalls = drawCalls;
    snap.triangles = tris;
    snap.villagerCount = static_cast<uint32_t>(villagers_.size());
    snap.animalCount = static_cast<uint32_t>(animals_.size());

    uint32_t idleCount{0};
    for (const auto& v : villagers_) {
        if (v.state == VillagerState::Idle)
            ++idleCount;
    }
    snap.popIdle = idleCount;

    for (const auto& q : quests_) {
        snap.quests.push_back(q);
    }

    for (const auto& b : buildings_) {
        if (snap.warnings.size() < 6) {
            if (b.missingInputWarning) {
                snap.warnings.push_back({b.id, b.worldAabb.Center() + glm::vec3{0.0f, 1.8f, 0.0f}, "Input fehlt"});
            } else if (b.storageFullWarning) {
                snap.warnings.push_back({b.id, b.worldAabb.Center() + glm::vec3{0.0f, 1.8f, 0.0f}, "Lager voll"});
            }
        }
        if (selectedBuildingId && *selectedBuildingId == b.id) {
            SelectedBuildingInfo info{};
            info.entityId = b.id;
            info.typeId = b.typeId;
            info.displayName = b.displayName;
            info.phase = b.phase;
            info.paused = b.paused;
            info.progress01 =
                (b.phase == BuildingPhase::Constructing)
                    ? std::clamp(b.buildProgressSec / std::max(0.1f, b.buildDurationSec), 0.0f, 1.0f)
                    : ((b.durationSec > 0.0f) ? std::clamp(b.progressSec / b.durationSec, 0.0f, 1.0f) : 0.0f);
            info.inputs = b.inputs;
            info.outputs = b.outputs;
            info.workersAssigned = b.workersAssigned;
            info.workersRequired = b.workersRequired;
            if (const auto it{defs_.find(b.typeId)}; it != defs_.end() && !it->second.upgradeTo.empty()) {
                info.upgradeTo = it->second.upgradeTo;
                info.canAffordUpgrade = CanAfford(it->second.upgradeCost);
            }
            snap.selectedBuilding = std::move(info);
        }
    }

    if (selectedVillagerId) {
        for (const auto& v : villagers_) {
            if (v.id == *selectedVillagerId) {
                SelectedVillagerInfo vi{};
                vi.entityId = v.id;
                vi.role = v.role;
                vi.state = v.state;
                vi.item = v.item;
                vi.carrying = v.carryingVisual;
                for (const auto& b : buildings_) {
                    if (b.id == v.targetBuildingId) {
                        vi.targetName = b.displayName;
                        break;
                    }
                }
                snap.selectedVillager = std::move(vi);
                break;
            }
        }
    }

    return snap;
}

std::vector<AudioEvent> SettlementWorld::ConsumeAudioEvents() {
    auto out{std::move(audioEvents_)};
    audioEvents_.clear();
    return out;
}

std::vector<uint32_t> SettlementWorld::ConsumeCompletedBuildings() {
    auto out{std::move(completedBuildingEvents_)};
    completedBuildingEvents_.clear();
    return out;
}

std::vector<uint32_t> SettlementWorld::ConsumeDemolishedBuildings() {
    auto out{std::move(demolishedBuildingEvents_)};
    demolishedBuildingEvents_.clear();
    return out;
}

std::vector<ProductionPopupEvent> SettlementWorld::ConsumeProductionPopups() {
    auto out{std::move(popupEvents_)};
    popupEvents_.clear();
    return out;
}

std::string SettlementWorld::SerializeJson() const {
    nlohmann::json root{};
    root["time_of_day"] = timeOfDay;
    root["weather"] = (weather == WeatherKind::Rain) ? "rain" : "sunny";
    root["bread_total"] = breadProducedTotal_;
    root["tools_total"] = toolsProducedTotal_;

    nlohmann::json resObj = nlohmann::json::object();
    for (size_t i{0}; i < kItemCount; ++i) {
        resObj[std::string{ItemKindToString(static_cast<ItemKind>(i))}] = resources_.totals[i];
    }
    root["resources"] = resObj;

    nlohmann::json bArr = nlohmann::json::array();
    for (const auto& b : buildings_) {
        bArr.push_back({
            {"type", b.typeId},
            {"gx", b.gridPos.x},
            {"gz", b.gridPos.y},
            {"rot_deg", glm::degrees(b.rotYRad)},
            {"paused", b.paused},
            {"active", b.phase == BuildingPhase::Active},
            {"workers", b.workersAssigned},
            {"inputs", b.inputs},
            {"outputs", b.outputs},
        });
    }
    root["buildings"] = bArr;

    nlohmann::json roadsArr = nlohmann::json::array();
    for (int gz{0}; gz < NavGrid::kDim; ++gz) {
        for (int gx{0}; gx < NavGrid::kDim; ++gx) {
            const CellKind c{navGrid_.GetCell(gx, gz)};
            if (c == CellKind::RoadDirt || c == CellKind::RoadCobble) {
                roadsArr.push_back({gx, gz, c == CellKind::RoadCobble});
            }
        }
    }
    root["roads"] = roadsArr;
    root["landscape"] = nlohmann::json::parse(terrain_.SerializeLandscapeJson());

    return root.dump(2);
}

bgl::core::Result<void> SettlementWorld::DeserializeJson(std::string_view jsonText) {
    nlohmann::json root = nlohmann::json::parse(jsonText.begin(), jsonText.end(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected("Invalid save JSON");
    }

    terrain_.Initialize();
    if (root.contains("landscape") && root["landscape"].is_object()) {
        (void)terrain_.DeserializeLandscapeJson(root["landscape"].dump());
    }
    navGrid_.InitFromTerrain(terrain_);
    buildings_.clear();
    villagers_.clear();
    animals_.clear();
    decoProps_.clear();
    nextEntityId_ = 1;

    timeOfDay = root.value("time_of_day", 13.5f);
    weather = (root.value("weather", std::string{"sunny"}) == "rain") ? WeatherKind::Rain : WeatherKind::Sunny;
    breadProducedTotal_ = root.value("bread_total", 0u);
    toolsProducedTotal_ = root.value("tools_total", 0u);

    if (root.contains("resources") && root["resources"].is_object()) {
        for (size_t i{0}; i < kItemCount; ++i) {
            const std::string key{ItemKindToString(static_cast<ItemKind>(i))};
            resources_.totals[i] = root["resources"].value(key, 0u);
        }
    }

    if (root.contains("roads") && root["roads"].is_array()) {
        for (const auto& r : root["roads"]) {
            if (r.is_array() && r.size() >= 3) {
                const int gx{r[0].get<int>()};
                const int gz{r[1].get<int>()};
                const bool cobble{r[2].get<bool>()};
                navGrid_.SetCell(gx, gz, cobble ? CellKind::RoadCobble : CellKind::RoadDirt);
                terrain_.PaintRoad(gx, gz, 1, cobble);
            }
        }
    }

    if (root.contains("buildings") && root["buildings"].is_array()) {
        for (const auto& jb : root["buildings"]) {
            const std::string typeId{jb.value("type", std::string{})};
            const int gx{jb.value("gx", 128)};
            const int gz{jb.value("gz", 128)};
            const float rot{jb.value("rot_deg", 0.0f)};
            const bool active{jb.value("active", true)};
            if (auto id{PlaceBuilding(typeId, gx, gz, rot, true)}; id) {
                for (auto& b : buildings_) {
                    if (b.id == *id) {
                        b.phase = active ? BuildingPhase::Active : BuildingPhase::Constructing;
                        b.paused = jb.value("paused", false);
                        b.workersAssigned = jb.value("workers", b.workersRequired);
                        if (jb.contains("inputs") && jb["inputs"].is_array() && jb["inputs"].size() <= kItemCount) {
                            const auto& arr{jb["inputs"]};
                            for (size_t k{0}; k < arr.size(); ++k) {
                                b.inputs[k] = arr[k].get<uint32_t>();
                            }
                        }
                        if (jb.contains("outputs") && jb["outputs"].is_array() && jb["outputs"].size() <= kItemCount) {
                            const auto& arr{jb["outputs"]};
                            for (size_t k{0}; k < arr.size(); ++k) {
                                b.outputs[k] = arr[k].get<uint32_t>();
                            }
                        }
                        break;
                    }
                }
            }
        }
    }

    SpawnVillager(VillagerRole::Baker, {1.5f, terrain_.HeightAt(1.5f, 3.5f), 3.5f}, 0);
    SpawnVillager(VillagerRole::Builder, {-8.0f, terrain_.HeightAt(-8.0f, 3.0f), 3.0f}, 0);
    SpawnVillager(VillagerRole::Farmer, {-14.0f, terrain_.HeightAt(-14.0f, -8.0f), -8.0f}, 0);
    SpawnVillager(VillagerRole::General, {6.0f, terrain_.HeightAt(6.0f, -2.0f), -2.0f}, 0);
    SpawnAnimalsAroundVillage();
    UpdateQuests();
    return {};
}

} // namespace medieval::sim
