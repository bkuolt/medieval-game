/**
 * @file test_terrain.cpp
 * @brief Unit tests for TerrainWorld heightmap continuity, river channel, quarry slope, and splatmap painting.
 */
#include "sim/TerrainWorld.hpp"
#include <cmath>
#include <gtest/gtest.h>

namespace {

using medieval::sim::TerrainWorld;

TEST(TerrainWorldTest, VillagePlazaIsFlatAndDry) {
    TerrainWorld terrain{};
    EXPECT_NEAR(terrain.HeightAt(0.0f, 0.0f), 0.0f, 0.05f);
    EXPECT_NEAR(terrain.HeightAt(-10.0f, -10.0f), 0.0f, 0.05f);
    EXPECT_GT(terrain.HeightAt(0.0f, 0.0f), TerrainWorld::kWaterLevel + 0.5f);
}

TEST(TerrainWorldTest, CreekChannelIsBelowWaterLevel) {
    TerrainWorld terrain{};
    const float rz{medieval::sim::RiverCenterZ(0.0f)};
    EXPECT_LT(terrain.HeightAt(0.0f, rz), TerrainWorld::kWaterLevel - 0.3f);
}

TEST(TerrainWorldTest, QuarryPlateauRisesInNorthwest) {
    TerrainWorld terrain{};
    EXPECT_GT(terrain.HeightAt(-56.0f, -46.0f), 5.0f);
    const glm::vec3 n{terrain.NormalAt(-56.0f, -46.0f)};
    EXPECT_GT(n.y, 0.5f);
}

TEST(TerrainWorldTest, PaintRoadMarksSplatmapDirtyAndUpdatesDirtChannel) {
    TerrainWorld terrain{};
    terrain.ClearSplatmapDirty();
    EXPECT_FALSE(terrain.IsSplatmapDirty());

    terrain.PaintRoad(120, 120, 2, false);
    EXPECT_TRUE(terrain.IsSplatmapDirty());
    const auto splat{terrain.SplatmapRgba()};
    const size_t idx{(120u * TerrainWorld::kSplatDim + 120u) * 4u};
    EXPECT_GT(splat[idx + 1], 180u);
}

TEST(TerrainWorldTest, SculptAndLandscapeSaveLoadRoundTrip) {
    TerrainWorld terrain{};
    const float before{terrain.HeightAt(20.0f, 20.0f)};
    terrain.SculptHeight(128 + 20, 128 + 20, 4, 2.5f);
    EXPECT_GT(terrain.HeightAt(20.0f, 20.0f), before + 1.5f);

    const std::string json{terrain.SerializeLandscapeJson()};
    TerrainWorld loaded{};
    ASSERT_TRUE(loaded.DeserializeLandscapeJson(json).has_value());
    EXPECT_NEAR(loaded.HeightAt(20.0f, 20.0f), terrain.HeightAt(20.0f, 20.0f), 0.01f);

    // Road ramp carving & desire heat accumulation
    terrain.CarveRoadRamp(128, 128, 128 + 20, 128 + 20, 2.2f);
    terrain.AccumulateDesireHeat(2.0f, 2.0f, 0.8f);
    terrain.FlushDesireWearToSplat();
    EXPECT_TRUE(terrain.IsSplatmapDirty());
}

} // namespace
