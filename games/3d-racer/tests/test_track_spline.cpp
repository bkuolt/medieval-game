#include "sim/TrackSpline.hpp"
#include <cmath>
#include <gtest/gtest.h>

using namespace racer::sim;

namespace {

std::vector<TrackControlPoint> MakeOvalPoints(float rx = 120.0f, float rz = 80.0f, float bankDeg = 5.0f) {
    std::vector<TrackControlPoint> pts;
    constexpr int kN = 12;
    for (int i = 0; i < kN; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(kN) * 6.2831853f;
        TrackControlPoint cp{};
        cp.pos = glm::vec3{std::cos(a) * rx, 2.0f + std::sin(a) * 3.0f, std::sin(a) * rz};
        cp.width = 14.0f;
        cp.bankDeg = bankDeg;
        pts.push_back(cp);
    }
    return pts;
}

} // namespace

TEST(TrackSplineTest, ClosureOrthogonalityAndSignedDeltaS) {
    TrackSpline spline{};
    ASSERT_TRUE(spline.Build(MakeOvalPoints()).has_value());
    const float L = spline.GetTotalLength();
    ASSERT_GT(L, 400.0f);

    const TrackSample s0 = spline.EvaluateAtS(0.0f);
    const TrackSample sL = spline.EvaluateAtS(L);
    EXPECT_NEAR(glm::distance(s0.pos, sL.pos), 0.0f, 1e-3f);

    // Check right-handed orthonormal frame along entire loop
    for (int i = 0; i < 40; ++i) {
        const float s = (static_cast<float>(i) / 40.0f) * L;
        const TrackSample sample = spline.EvaluateAtS(s);
        EXPECT_NEAR(glm::length(sample.tangent), 1.0f, 1e-4f);
        EXPECT_NEAR(glm::length(sample.right), 1.0f, 1e-4f);
        EXPECT_NEAR(glm::length(sample.up), 1.0f, 1e-4f);
        EXPECT_NEAR(glm::dot(sample.tangent, sample.up), 0.0f, 1e-3f);
        EXPECT_NEAR(glm::dot(sample.tangent, sample.right), 0.0f, 1e-3f);
        EXPECT_NEAR(glm::dot(sample.right, sample.up), 0.0f, 1e-3f);
    }

    EXPECT_NEAR(spline.SignedDeltaS(L - 5.0f, 3.0f), 8.0f, 1e-3f);
    EXPECT_NEAR(spline.SignedDeltaS(3.0f, L - 5.0f), -8.0f, 1e-3f);
}

TEST(TrackSplineTest, FigureEightOverpassSeparatesLowerAndUpperDecks) {
    // Figure-8 crossing at (0, y, 0): lower deck at y = 0, upper bridge deck at y = 12 m
    std::vector<TrackControlPoint> pts{
        {.pos = {0.0f, 0.0f, 0.0f}, .width = 14.0f},
        {.pos = {60.0f, 0.0f, -60.0f}, .width = 14.0f},
        {.pos = {120.0f, 3.0f, 0.0f}, .width = 14.0f},
        {.pos = {60.0f, 8.0f, 60.0f}, .width = 14.0f},
        {.pos = {0.0f, 12.0f, 0.0f}, .width = 14.0f, .isElevatedBridge = true},
        {.pos = {-60.0f, 8.0f, -60.0f}, .width = 14.0f},
        {.pos = {-120.0f, 3.0f, 0.0f}, .width = 14.0f},
        {.pos = {-60.0f, 0.0f, 60.0f}, .width = 14.0f},
    };

    TrackSpline spline{};
    ASSERT_TRUE(spline.Build(pts).has_value());

    const TrackProjection lowProj = spline.ProjectPoint(glm::vec3{0.0f, 0.2f, 0.0f});
    const TrackProjection highProj = spline.ProjectPoint(glm::vec3{0.0f, 11.8f, 0.0f});

    EXPECT_NEAR(lowProj.trackY, 0.0f, 1.5f);
    EXPECT_NEAR(highProj.trackY, 12.0f, 1.5f);
    EXPECT_GT(std::abs(spline.SignedDeltaS(lowProj.s, highProj.s)), 100.0f);
}
