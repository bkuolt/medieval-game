#include "sim/ConfigLoader.hpp"
#include "sim/RaceWorld.hpp"
#include <gtest/gtest.h>

using namespace racer::sim;

TEST(RacerSmokeTest, LoadsDefaultCarAndCoralCoastTrack) {
    auto carRes = ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json");
    ASSERT_TRUE(carRes.has_value()) << carRes.error();
    EXPECT_EQ(carRes->id, "drift_coupe_01");
    EXPECT_FLOAT_EQ(carRes->physics.topSpeedNormalKmh, 235.0f);

    auto trackRes = ConfigLoader::LoadTrackDef("games/3d-racer/data/tracks/coral_coast.json");
    ASSERT_TRUE(trackRes.has_value()) << trackRes.error();
    EXPECT_EQ(trackRes->id, "coral_coast");
    EXPECT_GE(trackRes->controlPoints.size(), 18u);

    RaceWorld world{};
    auto initRes = world.Initialize(*carRes, *trackRes);
    ASSERT_TRUE(initRes.has_value()) << initRes.error();
    EXPECT_GT(world.GetTrack().GetTotalLength(), 1500.0f);
    EXPECT_LT(world.GetTrack().GetTotalLength(), 3500.0f);
}

TEST(RacerSmokeTest, RejectsInvalidCarAndTrackConfigs) {
    CarConfig badCar{};
    badCar.physics.gearTopSpeedsKmh = {55.0f, 100.0f, 95.0f, 180.0f, 220.0f, 280.0f};
    EXPECT_FALSE(ConfigLoader::ValidateCarConfig(badCar).has_value());

    TrackDef badTrack{};
    badTrack.controlPoints.resize(3);
    EXPECT_FALSE(ConfigLoader::ValidateTrackDef(badTrack).has_value());
}
