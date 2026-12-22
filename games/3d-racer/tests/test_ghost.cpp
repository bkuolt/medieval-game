#include "sim/GhostRecorder.hpp"
#include <filesystem>
#include <gtest/gtest.h>

TEST(GhostRecorderTest, RecordSaveLoadAndInterpolate) {
    racer::sim::GhostRecorder rec{};
    racer::sim::ArcadeCarState st{};
    for (int i{0}; i <= 30; ++i) {
        const float t{static_cast<float>(i) * (1.0f / 15.0f)};
        st.worldPos = glm::vec3{0.0f, 2.0f, -t * 50.0f};
        st.yawRad = 0.0f;
        st.speedKmh = 180.0f;
        rec.RecordStep(1.0f / 15.0f, t, st);
    }
    EXPECT_TRUE(rec.CommitLapIfBest(42.5));
    EXPECT_TRUE(rec.HasPlaybackGhost());

    const auto tmpPath{std::filesystem::temp_directory_path() / "bgl_test_ghost.ghost"};
    EXPECT_TRUE(rec.SaveToFile(tmpPath));

    racer::sim::GhostRecorder loaded{};
    EXPECT_TRUE(loaded.LoadFromFile(tmpPath));
    EXPECT_NEAR(loaded.GetBestLapTimeSec(), 42.5, 1e-6);

    const auto sample{loaded.SamplePlayback(1.0f)};
    ASSERT_TRUE(sample.has_value());
    EXPECT_NEAR(sample->pos.z, -50.0f, 1.5f);
    EXPECT_NEAR(sample->speedKmh, 180.0f, 1.0f);

    std::error_code ec{};
    std::filesystem::remove(tmpPath, ec);
}
