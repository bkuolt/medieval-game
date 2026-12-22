#include "sim/ConfigLoader.hpp"
#include "sim/RaceWorld.hpp"
#include <gtest/gtest.h>

TEST(AiRivalsTest, FiveRivalsAdvanceAndComputeRacePosition) {
    auto carCfg{racer::sim::ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json")};
    ASSERT_TRUE(carCfg.has_value()) << carCfg.error();
    auto trackDef{racer::sim::ConfigLoader::LoadTrackDef("games/3d-racer/data/tracks/coral_coast.json")};
    ASSERT_TRUE(trackDef.has_value()) << trackDef.error();

    racer::sim::RaceWorld world{};
    ASSERT_TRUE(world.Initialize(*carCfg, *trackDef, 3).has_value());
    EXPECT_EQ(world.GetRivals().size(), 5u);
    EXPECT_EQ(world.GetSessionState().racePosition, 6);
    EXPECT_EQ(world.GetSessionState().totalRacers, 6);

    // Run through countdown + 3 seconds of racing
    racer::sim::CarControlInput input{};
    input.throttle = 1.0f;
    for (int i{0}; i < 720; ++i) {
        world.Step(1.0f / 120.0f, input);
    }

    for (const auto& rival : world.GetRivals()) {
        EXPECT_GT(rival.car.GetState().speedKmh, 80.0f);
        EXPECT_GT(rival.totalProgressS, 40.0);
    }
    EXPECT_GE(world.GetSessionState().racePosition, 1);
    EXPECT_LE(world.GetSessionState().racePosition, 6);
}
