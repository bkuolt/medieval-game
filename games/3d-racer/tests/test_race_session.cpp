#include "sim/RaceWorld.hpp"
#include <cmath>
#include <gtest/gtest.h>

using namespace racer::sim;

namespace {

TrackDef MakeSmallLoopTrack() {
    TrackDef def{};
    def.id = "test_loop";
    def.name = "Test Loop";
    def.sectors = {0.33f, 0.66f};
    constexpr int kN = 12;
    for (int i = 0; i < kN; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(kN) * 6.2831853f;
        def.controlPoints.push_back(TrackControlPoint{
            .pos = {std::cos(a) * 60.0f, 1.0f, std::sin(a) * 60.0f},
            .width = 16.0f,
        });
    }
    return def;
}

} // namespace

TEST(RaceSessionTest, StartBoostWindowAndDeterministicReset) {
    CarConfig cfg{};
    TrackDef trackDef = MakeSmallLoopTrack();
    RaceWorld world{};
    ASSERT_TRUE(world.Initialize(cfg, trackDef, 3).has_value());

    constexpr float kDt = 1.0f / 120.0f;
    // Wait until t = 2.55 s (inside [-0.25..+0.08 s] window around 2.7 s GO!)
    for (int i = 0; i < 306; ++i) {
        world.Step(kDt, CarControlInput{});
    }
    EXPECT_EQ(world.GetSessionState().phase, RacePhase::Countdown);

    bool gotStartBoost = false;
    for (int i = 0; i < 30; ++i) {
        world.ClearEvents();
        world.Step(kDt, CarControlInput{.throttle = 1.0f});
        for (const auto& ev : world.GetLastEvents()) {
            if (ev.type == SimEventType::StartBoost) {
                gotStartBoost = true;
            }
        }
    }
    EXPECT_TRUE(gotStartBoost);
    EXPECT_EQ(world.GetSessionState().phase, RacePhase::Racing);

    // Deterministic zero-allocation ResetRace()
    world.ResetRace();
    EXPECT_EQ(world.GetSessionState().phase, RacePhase::Countdown);
    EXPECT_EQ(world.GetSessionState().currentLap, 1);
    EXPECT_DOUBLE_EQ(world.GetSessionState().totalRaceTimeSec, 0.0);
    EXPECT_FLOAT_EQ(world.GetCarState().speedMs, 0.0f);
}

TEST(RaceSessionTest, SubTickLapTimesSumToTotalTimeAndAntiShortcut) {
    TrackDef trackDef = MakeSmallLoopTrack();
    TrackSpline track{};
    ASSERT_TRUE(track.Build(trackDef.controlPoints).has_value());
    const float L = track.GetTotalLength();

    CarConfig cfg{};
    ArcadeCar car{};
    car.Reset(cfg, track, 2.0f);
    RaceSession session{};
    session.Reset(trackDef.sectors, 3);

    std::vector<SimEvent> events;
    constexpr float kDt = 1.0f / 120.0f;

    // Finish countdown
    for (int i = 0; i < 330; ++i) {
        session.Step(kDt, 2.0f, car.GetState(), CarControlInput{}, track, car, events);
    }
    ASSERT_EQ(session.GetState().phase, RacePhase::Racing);

    // Anti-shortcut: crossing finish line backwards without sectors does NOT advance lap
    ArcadeCarState fakeState = car.GetState();
    fakeState.s = L - 2.0f;
    session.Step(kDt, 2.0f, fakeState, CarControlInput{}, track, car, events);
    EXPECT_EQ(session.GetState().currentLap, 1);

    // Advance smoothly forward around 3 full laps
    float s = 2.0f;
    constexpr float kStepDist = 0.65f; // ~78 m/s
    int safety = 0;
    while (session.GetState().phase != RacePhase::Finished && safety++ < 20000) {
        const float prevS = s;
        s = track.WrapS(s + kStepDist);
        fakeState.s = s;
        const TrackSample samp = track.EvaluateAtS(s);
        fakeState.yawRad = std::atan2(samp.tangent.x, -samp.tangent.z);
        session.Step(kDt, prevS, fakeState, CarControlInput{.throttle = 1.0f}, track, car, events);
    }

    ASSERT_EQ(session.GetState().phase, RacePhase::Finished);
    const auto& st = session.GetState();
    const double sumLaps = st.lapTimesSec[0] + st.lapTimesSec[1] + st.lapTimesSec[2];
    EXPECT_NEAR(sumLaps, st.totalRaceTimeSec, 0.001);
}
