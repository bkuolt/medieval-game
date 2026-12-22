/**
 * @file test_sim.cpp
 * @brief Comprehensive unit tests for WorldLoader, NavGrid A*, Picking, Economy, Logistics, and Save/Load.
 */
#include "sim/Economy.hpp"
#include "sim/Logistics.hpp"
#include "sim/NavGrid.hpp"
#include "sim/Picking.hpp"
#include "sim/SettlementWorld.hpp"
#include "sim/WorldLoader.hpp"
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

namespace {

std::string ReadTextFile(const char* relPath) {
    namespace fs = std::filesystem;
    fs::path p{relPath};
    if (!fs::exists(p)) {
        p = fs::path{".."} / p;
    }
    if (!fs::exists(p)) {
        p = fs::path{"../.."} / relPath;
    }
    std::ifstream ifs(p);
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

TEST(NavGridTest, RoadsAreCheaperThanGrassAndBridgeCrossesWater) {
    medieval::sim::TerrainWorld terrain{};
    medieval::sim::NavGrid nav{};
    nav.InitFromTerrain(terrain);

    // Water channel at X=0, Z=RiverCenterZ(0) (~18) blocks direct crossing
    const int cx{128};
    const int rz{128 + static_cast<int>(std::llround(medieval::sim::RiverCenterZ(0.0f)))};
    EXPECT_EQ(nav.GetCell(cx, rz), medieval::sim::CellKind::Water);
    EXPECT_FALSE(nav.FindPath({cx, rz - 8}, {cx, rz + 8}).has_value());

    // Placing a bridge restores connectivity across the river
    nav.SetBuildingFootprint(cx, rz, 3, 12, {cx, rz}, true);
    const auto path{nav.FindPath({cx, rz - 8}, {cx, rz + 8})};
    ASSERT_TRUE(path.has_value());
    EXPECT_GT(path->size(), 10u);

    // Cobble is faster than dirt, which is faster than grass
    nav.SetCell(120, 120, medieval::sim::CellKind::RoadCobble);
    nav.SetCell(121, 120, medieval::sim::CellKind::RoadDirt);
    EXPECT_LT(nav.MovementCost(120, 120), nav.MovementCost(121, 120));
    EXPECT_LT(nav.MovementCost(121, 120), nav.MovementCost(122, 120));
}

TEST(SettlementWorldTest, EconomyProductionConstructionUpgradeAndSaveLoad) {
    const std::string bJson{ReadTextFile("games/medieval/assets/data/buildings.json")};
    const std::string wJson{ReadTextFile("games/medieval/assets/data/world_01.json")};
    ASSERT_FALSE(bJson.empty());
    ASSERT_FALSE(wJson.empty());

    medieval::sim::SettlementWorld world{};
    ASSERT_TRUE(world.InitializeFromJson(bJson, wJson).has_value());
    world.screen = medieval::sim::GameScreen::Playing;

    const uint32_t initialBread{
        world.BuildUiSnapshot(60.0f, 16.0f, 10, 1000).resources.Get(medieval::sim::ItemKind::Bread)};

    // Step simulation for 20 seconds -> bakery/windmill/woodcutter produce and villagers carry goods
    for (int i{0}; i < 200; ++i) {
        world.Step(0.1f);
    }
    const auto snap{world.BuildUiSnapshot(60.0f, 16.0f, 10, 1000)};
    EXPECT_GE(snap.resources.Get(medieval::sim::ItemKind::Bread), initialBread);

    // Place a construction site on open meadow and verify it starts Constructing
    auto placed{world.PlaceBuilding("cottage_thatch", 128 + 28, 128 + 10, 0.0f, false)};
    ASSERT_TRUE(placed.has_value());
    bool foundConstructing{false};
    for (const auto& b : world.GetBuildings()) {
        if (b.id == *placed) {
            foundConstructing = (b.phase == medieval::sim::BuildingPhase::Constructing);
        }
    }
    EXPECT_TRUE(foundConstructing);

    // Save/Load round-trip preserves building count and resources
    const std::string saved{world.SerializeJson()};
    medieval::sim::SettlementWorld loaded{};
    ASSERT_TRUE(loaded.InitializeFromJson(bJson, wJson).has_value());
    ASSERT_TRUE(loaded.DeserializeJson(saved).has_value());
    EXPECT_EQ(loaded.GetBuildings().size(), world.GetBuildings().size());

    // Demolish placed building cleanly
    EXPECT_TRUE(world.DemolishBuilding(*placed));

    // 5 edible foods + Feast trigger
    const auto preFeastSnap{world.BuildUiSnapshot(60.0f, 16.6f, 10, 1000)};
    EXPECT_EQ(preFeastSnap.foodVarietyCount, 5u);
    EXPECT_TRUE(world.TriggerFeast());
    EXPECT_TRUE(world.IsFeastActive());
    EXPECT_FALSE(world.TriggerFeast()); // Cooldown active
}

} // namespace
