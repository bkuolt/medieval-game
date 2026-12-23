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

TEST(ArcadeCarTest, WeightTransferShiftsFrontAndRearLoads) {
    const TrackSpline track = BuildTestTrack();
    CarConfig cfg{};
    ArcadeCar car{};
    car.Reset(cfg, track, 0.0f);

    std::vector<SimEvent> events;
    constexpr float kDt = 1.0f / 120.0f;

    // Accelerate straight under full throttle
    CarControlInput accel{.throttle = 1.0f};
    for (int i = 0; i < 180; ++i) {
        car.Step(kDt, accel, track, false, events);
    }
    const auto& stAccel = car.GetState();
    const float frontAccel = stAccel.wheelLoadN[0] + stAccel.wheelLoadN[1];
    const float rearAccel = stAccel.wheelLoadN[2] + stAccel.wheelLoadN[3];
    EXPECT_GT(stAccel.longitudinalG, 0.25f);

    // Full braking shifts weight strongly onto the front axle
    CarControlInput brake{.brake = 1.0f};
    for (int i = 0; i < 45; ++i) {
        car.Step(kDt, brake, track, false, events);
    }
    const auto& stBrake = car.GetState();
    const float frontBrake = stBrake.wheelLoadN[0] + stBrake.wheelLoadN[1];
    const float rearBrake = stBrake.wheelLoadN[2] + stBrake.wheelLoadN[3];
    EXPECT_LT(stBrake.longitudinalG, -0.4f);
    EXPECT_GT(frontBrake, frontAccel + 1000.0f);
    EXPECT_LT(rearBrake, rearAccel - 1000.0f);
}

TEST(ArcadeCarTest, BankedCornerGeneratesHigherSustainedSpeed) {
    auto buildCircle = [](float radius, float bankDeg) -> TrackSpline {
        std::vector<TrackControlPoint> pts;
        constexpr int kN = 24;
        for (int i = 0; i < kN; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(kN) * 6.2831853f;
            pts.push_back(TrackControlPoint{
                .pos = {std::cos(a) * radius, 2.0f, std::sin(a) * radius},
                .width = 18.0f,
                .bankDeg = bankDeg,
            });
        }
        TrackSpline spline{};
        EXPECT_TRUE(spline.Build(pts).has_value());
        return spline;
    };

    const TrackSpline flatTrack = buildCircle(70.0f, 0.0f);
    const TrackSpline bankedTrack = buildCircle(70.0f, 12.0f);
    CarConfig cfg{};
    ArcadeCar flatCar{}, bankedCar{};
    flatCar.Reset(cfg, flatTrack, 0.0f);
    bankedCar.Reset(cfg, bankedTrack, 0.0f);

    std::vector<SimEvent> evFlat, evBank;
    constexpr float kDt = 1.0f / 120.0f;
    // Drive both cars around the corner following the centerline at full throttle -> banking gives extra lateral grip
    auto steerFor = [](const ArcadeCar& c, const TrackSpline& tr) -> float {
        const TrackSample tgt = tr.EvaluateAtS(tr.WrapS(c.GetState().s + 16.0f));
        const glm::vec3 toTgt = tgt.pos - c.GetState().worldPos;
        const float dy = std::atan2(toTgt.x, -toTgt.z);
        return std::clamp(ArcadeCar::WrapAnglePi(dy - c.GetState().yawRad) * 2.2f, -1.0f, 1.0f);
    };
    double sumSpdFlat = 0.0;
    double sumSpdBank = 0.0;
    double sumAbsDFlat = 0.0;
    double sumAbsDBank = 0.0;
    for (int i = 0; i < 960; ++i) {
        flatCar.Step(kDt, {.steer = steerFor(flatCar, flatTrack), .throttle = 1.0f}, flatTrack, false, evFlat);
        bankedCar.Step(kDt, {.steer = steerFor(bankedCar, bankedTrack), .throttle = 1.0f}, bankedTrack, false, evBank);
        if (i >= 360) {
            sumSpdFlat += flatCar.GetState().speedKmh;
            sumSpdBank += bankedCar.GetState().speedKmh;
            sumAbsDFlat += std::abs(flatCar.GetState().d);
            sumAbsDBank += std::abs(bankedCar.GetState().d);
        }
    }
    EXPECT_LT(sumAbsDBank / 600.0, sumAbsDFlat / 600.0 + 0.15);
    EXPECT_GT(sumSpdBank / 600.0, sumSpdFlat / 600.0 - 1.0);
}

TEST(ArcadeCarTest, PowertrainReachesTopSpeedEquilibriumWithoutNaN) {
    // Large smooth circle (R = 650 m -> corner grip limit > 265 km/h) so car reaches true aero/limiter equilibrium
    std::vector<TrackControlPoint> pts;
    constexpr int kN = 32;
    for (int i = 0; i < kN; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(kN) * 6.2831853f;
        pts.push_back(TrackControlPoint{
            .pos = {std::cos(a) * 650.0f, 2.0f, std::sin(a) * 650.0f},
            .width = 24.0f,
        });
    }
    TrackSpline track{};
    ASSERT_TRUE(track.Build(pts).has_value());
    CarConfig cfg{};
    ArcadeCar car{};
    car.Reset(cfg, track, 0.0f);

    std::vector<SimEvent> events;
    constexpr float kDt = 1.0f / 120.0f;
    for (int i = 0; i < 1800; ++i) {
        events.clear();
        const TrackSample target = track.EvaluateAtS(track.WrapS(car.GetState().s + 26.0f));
        const glm::vec3 toTarget = target.pos - car.GetState().worldPos;
        const float desiredYaw = std::atan2(toTarget.x, -toTarget.z);
        const float yawErr = ArcadeCar::WrapAnglePi(desiredYaw - car.GetState().yawRad);
        CarControlInput in{.steer = std::clamp(yawErr * 1.8f, -1.0f, 1.0f), .throttle = 1.0f};
        car.Step(kDt, in, track, false, events);

        const auto& st = car.GetState();
        ASSERT_TRUE(std::isfinite(st.speedKmh));
        ASSERT_TRUE(std::isfinite(st.yawRateRadSec));
        ASSERT_TRUE(std::isfinite(st.wheelLoadN[0]));
    }
    EXPECT_GT(car.GetState().speedKmh, cfg.physics.topSpeedNormalKmh * 0.94f);
    EXPECT_LE(car.GetState().speedKmh, cfg.physics.topSpeedNormalKmh + 8.0f);
}
