#include "sim/ArcadeCar.hpp"
#include "sim/TrackSpline.hpp"
#include <cmath>
#include <gtest/gtest.h>
#include <random>

using namespace racer::sim;

namespace {

TrackSpline BuildTestTrack(float width = 14.0f) {
    std::vector<TrackControlPoint> pts;
    constexpr int kN = 16;
    for (int i = 0; i < kN; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(kN) * 6.2831853f;
        pts.push_back(TrackControlPoint{
            .pos = {std::cos(a) * 200.0f, 2.0f, std::sin(a) * 200.0f},
            .width = width,
            .curbLeft = true,
            .curbRight = true,
        });
    }
    TrackSpline spline{};
    EXPECT_TRUE(spline.Build(pts).has_value());
    return spline;
}

} // namespace

TEST(ArcadeCarTest, DriftFsmTransitionsSlipClampAndSwitchCombo) {
    const TrackSpline track = BuildTestTrack();
    CarConfig cfg{};
    ArcadeCar car{};
    car.Reset(cfg, track, 0.0f);

    std::vector<SimEvent> events;
    constexpr float kDt = 1.0f / 120.0f;

    // 1. Accelerate straight to > 120 km/h
    CarControlInput accel{.throttle = 1.0f};
    for (int i = 0; i < 420; ++i) {
        car.Step(kDt, accel, track, false, events);
    }
    ASSERT_GT(car.GetState().speedKmh, 120.0f);
    EXPECT_EQ(car.GetState().driftState, DriftState::NormalGrip);

    // 2. Initiate right drift
    CarControlInput driftRight{.steer = 0.85f, .throttle = 1.0f, .driftHeld = true, .driftPressed = true};
    car.Step(kDt, driftRight, track, false, events);
    EXPECT_EQ(car.GetState().driftState, DriftState::DriftInitiation);

    driftRight.driftPressed = false;
    for (int i = 0; i < 120; ++i) {
        car.Step(kDt, driftRight, track, false, events);
        EXPECT_LE(std::abs(car.GetState().slipAngleDeg), cfg.drift.maxAngleDeg + 0.5f);
    }
    EXPECT_EQ(car.GetState().driftState, DriftState::ActiveDrift);
    EXPECT_GT(car.GetState().boostPercent, 5.0f);

    // 3. Release drift to trigger ExitBoost (Mini/Super)
    CarControlInput exitInput{.steer = 0.0f, .throttle = 1.0f};
    car.Step(kDt, exitInput, track, false, events);
    EXPECT_EQ(car.GetState().driftState, DriftState::DriftExitBoost);
    EXPECT_GT(car.GetState().totalDriftPts, 0);

    // 4. Within switch window (0.85 s), initiate opposite (left) drift -> comboMult increments to 2
    CarControlInput driftLeft{.steer = -0.85f, .throttle = 1.0f, .driftHeld = true, .driftPressed = true};
    events.clear();
    car.Step(kDt, driftLeft, track, false, events);
    EXPECT_EQ(car.GetState().driftState, DriftState::DriftInitiation);
    EXPECT_EQ(car.GetState().comboMult, 2);
    bool sawSwitch = false;
    for (const auto& ev : events) {
        if (ev.type == SimEventType::DriftSwitch && ev.intVal == 2) {
            sawSwitch = true;
        }
    }
    EXPECT_TRUE(sawSwitch);
}

TEST(ArcadeCarTest, WallSlideClampsLateralOffset) {
    const TrackSpline track = BuildTestTrack();
    CarConfig cfg{};
    ArcadeCar car{};
    car.Reset(cfg, track, 0.0f);

    std::vector<SimEvent> events;
    constexpr float kDt = 1.0f / 120.0f;
    CarControlInput hardRight{.steer = 1.0f, .throttle = 1.0f};

    bool hitWall = false;
    for (int i = 0; i < 600; ++i) {
        car.Step(kDt, hardRight, track, false, events);
        const float maxAllowed = 7.0f - cfg.physics.carHalfWidthM + 0.05f;
        EXPECT_LE(std::abs(car.GetState().d), maxAllowed);
        if (car.GetState().inWallSlide) {
            hitWall = true;
        }
    }
    EXPECT_TRUE(hitWall);
}

TEST(ArcadeCarTest, TenThousandTickRandomFuzzNoNaN) {
    const TrackSpline track = BuildTestTrack();
    CarConfig cfg{};
    ArcadeCar car{};
    car.Reset(cfg, track, 0.0f);

    std::mt19937 rng{1337u};
    std::uniform_real_distribution<float> steerDist{-1.0f, 1.0f};
    std::uniform_real_distribution<float> unitDist{0.0f, 1.0f};

    std::vector<SimEvent> events;
    events.reserve(64);
    constexpr float kDt = 1.0f / 120.0f;

    for (int i = 0; i < 10000; ++i) {
        events.clear();
        CarControlInput in{};
        in.steer = steerDist(rng);
        in.throttle = unitDist(rng);
        in.brake = (unitDist(rng) < 0.15f) ? unitDist(rng) : 0.0f;
        in.driftHeld = unitDist(rng) < 0.3f;
        in.brakeTapped = unitDist(rng) < 0.05f;
        in.boostPressed = unitDist(rng) < 0.05f;
        in.boostHeld = in.boostPressed;
        car.Step(kDt, in, track, false, events);

        const auto& st = car.GetState();
        ASSERT_TRUE(std::isfinite(st.worldPos.x));
        ASSERT_TRUE(std::isfinite(st.worldPos.y));
        ASSERT_TRUE(std::isfinite(st.worldPos.z));
        ASSERT_TRUE(std::isfinite(st.speedMs));
        ASSERT_TRUE(std::isfinite(st.yawRad));
        ASSERT_TRUE(std::isfinite(st.slipAngleDeg));
        ASSERT_TRUE(std::isfinite(st.boostPercent));
        ASSERT_GE(st.speedMs, 0.0f);
        ASSERT_GE(st.boostPercent, 0.0f);
        ASSERT_LE(st.boostPercent, 100.01f);
    }
}
