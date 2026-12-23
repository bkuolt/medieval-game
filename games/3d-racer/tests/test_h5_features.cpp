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

TEST(H5FeaturesTest, ReverseTrackPreservesBoostPadsAndBarriers) {
    auto trackDefRes{ConfigLoader::LoadTrackDef("games/3d-racer/data/tracks/coral_coast.json")};
    ASSERT_TRUE(trackDefRes.has_value()) << trackDefRes.error();
    TrackDef fwd{*trackDefRes};
    TrackDef rev{fwd};
    ConfigLoader::ReverseTrackDef(rev);

    EXPECT_TRUE(rev.reverse);
    EXPECT_EQ(rev.controlPoints.size(), fwd.controlPoints.size());
    EXPECT_EQ(rev.boostPads.size(), fwd.boostPads.size());
    EXPECT_LT(rev.sectors[0], rev.sectors[1]);
    EXPECT_FLOAT_EQ(rev.sectors[0], 1.0f - fwd.sectors[1]);
    EXPECT_FLOAT_EQ(rev.sectors[1], 1.0f - fwd.sectors[0]);
    if (!fwd.boostPads.empty()) {
        EXPECT_FLOAT_EQ(rev.boostPads.front().dCenter, -fwd.boostPads.back().dCenter);
    }
    EXPECT_TRUE(ConfigLoader::ValidateTrackDef(rev).has_value());
    TrackSpline revSpline{};
    EXPECT_TRUE(revSpline.Build(rev.controlPoints, rev.boostPads).has_value());
    EXPECT_GT(revSpline.GetTotalLength(), 1000.0f);
}

TEST(H5FeaturesTest, GrandPrixScoresAndAdvancesFourRounds) {
    auto carCfg{ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json")};
    auto trackDef{ConfigLoader::LoadTrackDef("games/3d-racer/data/tracks/coral_coast.json")};
    ASSERT_TRUE(carCfg && trackDef);

    RaceWorld world{};
    world.SetGameMode(GameMode::GrandPrix);
    world.ResetGrandPrix();
    ASSERT_TRUE(world.Initialize(*carCfg, *trackDef, 3).has_value());

    for (int round{0}; round < 4; ++round) {
        const auto standings{world.GetStandings()};
        ASSERT_EQ(standings.size(), 6u);
        EXPECT_EQ(standings.front().position, 1);
        EXPECT_EQ(standings.back().position, 6);
        world.AdvanceGrandPrixStandings();
    }
    EXPECT_EQ(world.GetGrandPrixRound(), 4);
    int32_t totalPts{0};
    for (int32_t pts : world.GetGrandPrixAllPoints()) {
        totalPts += pts;
    }
    // 4 rounds * (10+6+4+3+2+1) = 4 * 26 = 104
    EXPECT_EQ(totalPts, 104);
}

TEST(H5FeaturesTest, AiDifficultyAndManualGearboxWork) {
    EXPECT_LT(AiRivalController::DifficultySpeedScale(AiDifficulty::Easy),
              AiRivalController::DifficultySpeedScale(AiDifficulty::Normal));
    EXPECT_LT(AiRivalController::DifficultySpeedScale(AiDifficulty::Normal),
              AiRivalController::DifficultySpeedScale(AiDifficulty::Pro));
    EXPECT_LT(AiRivalController::DifficultySpeedScale(AiDifficulty::Pro),
              AiRivalController::DifficultySpeedScale(AiDifficulty::Ace));

    auto carCfgRes{ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json")};
    ASSERT_TRUE(carCfgRes.has_value());
    CarConfig manualCfg{*carCfgRes};
    manualCfg.physics.manualGearbox = true;

    const TrackSpline oval{BuildOval()};
    ArcadeCar car{};
    car.Reset(manualCfg, oval, 2.0f, 0.0f);
    std::vector<SimEvent> evs{};

    // Accelerate without shifting -> must stay in gear 1!
    CarControlInput gas{.throttle = 1.0f};
    for (int i{0}; i < 240; ++i) {
        car.Step(1.0f / 120.0f, gas, oval, false, evs);
    }
    EXPECT_EQ(car.GetState().gear, 1);

    // Shift up -> gear 2, shift down -> gear 1
    CarControlInput up{.throttle = 1.0f, .shiftUpPressed = true};
    car.Step(1.0f / 120.0f, up, oval, false, evs);
    EXPECT_EQ(car.GetState().gear, 2);

    CarControlInput down{.throttle = 1.0f, .shiftDownPressed = true};
    car.Step(1.0f / 120.0f, down, oval, false, evs);
    EXPECT_EQ(car.GetState().gear, 1);
}

TEST(H5FeaturesTest, TrackCutInvalidatesTimeTrialLapAndWarns) {
    const TrackSpline oval{BuildOval()};
    auto carCfgRes{ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json")};
    ASSERT_TRUE(carCfgRes.has_value());
    ArcadeCar car{};
    car.Reset(*carCfgRes, oval, 10.0f, 0.0f);

    RaceSession session{};
    session.SetTimeTrialMode(true);
    session.Reset({0.33f, 0.66f}, 3);
    std::vector<SimEvent> evs{};
    for (int i{0}; i < 360; ++i) {
        session.Step(1.0f / 120.0f, 10.0f, car.GetState(), {}, oval, car, evs);
    }
    ASSERT_EQ(session.GetState().phase, RacePhase::Racing);

    // Simulate strong off-track corner cut for 0.85 s
    ArcadeCarState cutState{car.GetState()};
    cutState.d = 10.0f; // > halfWidth (7 m) + 1.4 m
    cutState.speedKmh = 120.0f;
    cutState.isAirborne = false;
    for (int i{0}; i < 105; ++i) {
        session.Step(1.0f / 120.0f, cutState.s, cutState, {}, oval, car, evs);
    }
    EXPECT_TRUE(session.GetState().cutWarningActive);
    EXPECT_TRUE(session.GetState().currentLapInvalidated);
}

TEST(H5FeaturesTest, GhostDeltaAt10mSamplesMonotonically) {
    GhostRecorder rec{};
    rec.ResetRecording();
    ArcadeCarState st{};
    for (int i{0}; i <= 60; ++i) {
        const float t{static_cast<float>(i) * 0.1f};
        const float s{static_cast<float>(i) * 3.0f}; // 0..180 m
        st.s = s;
        st.worldPos = {s, 0.0f, 0.0f};
        rec.RecordStepWithS(0.1f, t, s, st);
    }
    ASSERT_TRUE(rec.CommitLapIfBest(6.0));
    ASSERT_GT(rec.GetSplitTimesAt10m().size(), 10u);

    auto t20{rec.SampleTimeAtS(20.0f)};
    auto t60{rec.SampleTimeAtS(60.0f)};
    auto t120{rec.SampleTimeAtS(120.0f)};
    ASSERT_TRUE(t20.has_value() && t60.has_value() && t120.has_value());
    EXPECT_LT(*t20, *t60);
    EXPECT_LT(*t60, *t120);
}

TEST(H5FeaturesTest, EliminatorModeEliminatesLowestRacerAfterTwentySeconds) {
    auto carCfg{ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json")};
    auto trackDef{ConfigLoader::LoadTrackDef("games/3d-racer/data/tracks/coral_coast.json")};
    ASSERT_TRUE(carCfg.has_value() && trackDef.has_value());

    RaceWorld world{};
    ASSERT_TRUE(world.Initialize(*carCfg, *trackDef, 3).has_value());
    world.SetGameMode(GameMode::Eliminator);
    world.ResetRace();
    EXPECT_EQ(world.GetEliminatorActiveCount(), 6);
    EXPECT_FALSE(world.IsPlayerEliminated());

    // Advance 25 seconds of idle player input (3s countdown + 22s racing -> player is last & eliminated)
    const CarControlInput idle{};
    for (int i{0}; i < 25 * 60; ++i) {
        world.Step(1.0f / 60.0f, idle);
    }
    EXPECT_EQ(world.GetEliminatorActiveCount(), 5);
    EXPECT_TRUE(world.IsPlayerEliminated());
}

