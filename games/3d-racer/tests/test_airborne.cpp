#include "sim/ArcadeCar.hpp"
#include "sim/ConfigLoader.hpp"
#include "sim/TrackSpline.hpp"
#include <gtest/gtest.h>

TEST(AirborneTest, SharpCrestTriggersAirborneAndLandingEvent) {
    auto carCfg{racer::sim::ConfigLoader::LoadCarConfig("games/3d-racer/data/cars/coupe.json")};
    ASSERT_TRUE(carCfg.has_value());

    // Build a closed loop with a sharp jump crest near s = 260 m
    std::vector<racer::sim::TrackControlPoint> cps{
        {{0.0f, 0.0f, 0.0f}, 14.0f},
        {{0.0f, 0.0f, -140.0f}, 14.0f},
        {{0.0f, 9.5f, -240.0f}, 14.0f},
        {{0.0f, 0.0f, -340.0f}, 14.0f},
        {{140.0f, 0.0f, -340.0f}, 14.0f},
        {{140.0f, 0.0f, 0.0f}, 14.0f},
    };
    racer::sim::TrackSpline track{};
    ASSERT_TRUE(track.Build(cps, {}).has_value());

    racer::sim::ArcadeCar car{};
    car.Reset(*carCfg, track, 2.0f, 0.0f);
    racer::sim::CarControlInput input{};
    input.throttle = 1.0f;

    bool sawAirborne{false};
    bool sawLanding{false};
    std::vector<racer::sim::SimEvent> events{};
    for (int i{0}; i < 1200; ++i) {
        events.clear();
        car.Step(1.0f / 120.0f, input, track, false, events);
        if (car.GetState().isAirborne) {
            sawAirborne = true;
            // Verify wheels droop in mid-air
            EXPECT_LT(car.GetState().wheelOffsetY[0], 0.01f);
        }
        for (const auto& ev : events) {
            if (ev.type == racer::sim::SimEventType::AirborneLand) {
                sawLanding = true;
            }
        }
    }
    EXPECT_TRUE(sawAirborne);
    EXPECT_TRUE(sawLanding);
}
