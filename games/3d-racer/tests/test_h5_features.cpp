#include "sim/ConfigLoader.hpp"
#include "sim/RaceWorld.hpp"
#include <cmath>
#include <gtest/gtest.h>

using namespace racer::sim;

namespace {

TrackSpline BuildOval() {
    std::vector<TrackControlPoint> pts;
    constexpr int kN = 16;
    for (int i = 0; i < kN; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(kN) * 6.2831853f;
        pts.push_back(TrackControlPoint{
            .pos = {std::cos(a) * 200.0f, 2.0f, std::sin(a) * 200.0f},
            .width = 14.0f,
            .curbLeft = true,
            .curbRight = true,
        });
    }
    TrackSpline spline{};
    EXPECT_TRUE(spline.Build(pts).has_value());
    return spline;
}

} // namespace

TEST(H5FeaturesTest, ReverseGearAndSectorAntiCheat) {
    auto carCfg{ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json")};
    ASSERT_TRUE(carCfg.has_value()) << carCfg.error();
    auto trackDef{ConfigLoader::LoadTrackDef("games/3d-racer/data/tracks/bay_bridge_metro.json")};
    ASSERT_TRUE(trackDef.has_value()) << trackDef.error();

    RaceWorld world{};
    ASSERT_TRUE(world.Initialize(*carCfg, *trackDef, 3).has_value());

    // Skip countdown
    CarControlInput idle{};
    for (int i{0}; i < 360; ++i) {
        world.Step(1.0f / 120.0f, idle);
    }
    ASSERT_EQ(world.GetSessionState().phase, RacePhase::Racing);

    // Hold brake to engage reverse gear (requires > 0.18 s hold)
    CarControlInput rev{.brake = 1.0f};
    bool sawReverse{false};
    for (int i{0}; i < 180; ++i) {
        world.Step(1.0f / 120.0f, rev);
        if (world.GetCarState().isReversing) {
            sawReverse = true;
        }
    }
    EXPECT_TRUE(sawReverse);
    EXPECT_EQ(world.GetSessionState().currentLap, 1);
    EXPECT_EQ(world.GetSessionState().sectorMask, 0u);
}

TEST(H5FeaturesTest, WetPuddleMaskAndDynamicWeatherMorph) {
    const TrackSpline track{BuildOval()};
    float maxPuddle{0.0f};
    for (float s{0.0f}; s < track.GetTotalLength(); s += 8.0f) {
        maxPuddle = std::max(maxPuddle, ArcadeCar::EvaluateTrackPuddleMask(s, 0.0f, 14.0f));
    }
    EXPECT_GT(maxPuddle, 0.15f);

    auto carCfg{ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json")};
    auto trackDef{ConfigLoader::LoadTrackDef("games/3d-racer/data/tracks/coral_coast.json")};
    ASSERT_TRUE(carCfg && trackDef);
    RaceWorld world{};
    ASSERT_TRUE(world.Initialize(*carCfg, *trackDef, 3).has_value());
    world.SetDynamicWeather(true);
    world.SetWetWeather(true);
    EXPECT_NEAR(world.GetWeatherWetness(), 0.0f, 1e-4f);
    for (int i{0}; i < 720; ++i) { // 6 seconds -> ~50% wet
        world.Step(1.0f / 120.0f, {});
    }
    EXPECT_GT(world.GetWeatherWetness(), 0.40f);
    EXPECT_LT(world.GetWeatherWetness(), 0.60f);
}

TEST(H5FeaturesTest, GameModeTimeTrialAndGrandPrixScoring) {
    auto carCfg{ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json")};
    auto trackDef{ConfigLoader::LoadTrackDef("games/3d-racer/data/tracks/coral_coast.json")};
    ASSERT_TRUE(carCfg && trackDef);
    RaceWorld world{};
    world.SetGameMode(GameMode::TimeTrial);
    ASSERT_TRUE(world.Initialize(*carCfg, *trackDef, 3).has_value());
    EXPECT_EQ(world.GetSessionState().totalRacers, 1);

    world.SetGameMode(GameMode::GrandPrix);
    world.ResetGrandPrix();
    world.AdvanceGrandPrix(1); // +10
    world.AdvanceGrandPrix(2); // +6
    EXPECT_EQ(world.GetGrandPrixPoints(), 16);
    EXPECT_EQ(world.GetGrandPrixRound(), 2);
}

TEST(H5FeaturesTest, CityTrackValidAndAllFiveRivalsProgressCleanly) {
    auto carCfg{ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/phantom_r.json")};
    auto trackDef{ConfigLoader::LoadTrackDef("games/3d-racer/data/tracks/bay_bridge_metro.json")};
    ASSERT_TRUE(carCfg && trackDef);
    EXPECT_EQ(trackDef->theme.biome, "city");

    RaceWorld world{};
    ASSERT_TRUE(world.Initialize(*carCfg, *trackDef, 3).has_value());
    CarControlInput input{.throttle = 1.0f};
    for (int i{0}; i < 900; ++i) {
        world.Step(1.0f / 120.0f, input);
    }
    for (const auto& rv : world.GetRivals()) {
        EXPECT_TRUE(std::isfinite(rv.car.GetState().worldPos.x));
        EXPECT_GT(rv.totalProgressS, 80.0);
    }
}

