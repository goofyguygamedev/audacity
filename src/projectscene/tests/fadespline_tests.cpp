/*
 * Audacity: A Digital Audio Editor
 */
// daw/main: curve-adjustable fades

#include <gtest/gtest.h>

#include <cmath>

#include "au3-clip-processing/FadeSpline.h"

namespace {
FadeSpline spline(std::initializer_list<float> points)
{
    FadeSpline s;
    for (const float p : points) {
        s.y[s.count++] = p;
    }
    return s;
}
}

TEST(FadeSpline, NoPoints_IsLinear)
{
    const FadeSpline s;
    EXPECT_DOUBLE_EQ(s.evaluate(0.0), 0.0);
    EXPECT_DOUBLE_EQ(s.evaluate(0.3), 0.3);
    EXPECT_DOUBLE_EQ(s.evaluate(1.0), 1.0);
}

TEST(FadeSpline, EndsAreSilentAndUnfaded)
{
    const auto s = spline({ 0.9f, 0.1f, 0.7f });
    EXPECT_DOUBLE_EQ(s.evaluate(0.0), 0.0);
    EXPECT_DOUBLE_EQ(s.evaluate(1.0), 1.0);
    // Outside of the fade, clamped
    EXPECT_DOUBLE_EQ(s.evaluate(-1.0), 0.0);
    EXPECT_DOUBLE_EQ(s.evaluate(2.0), 1.0);
}

TEST(FadeSpline, PassesThroughEvenlySpacedPoints)
{
    const auto s = spline({ 0.8f, 0.2f, 0.6f });
    EXPECT_DOUBLE_EQ(FadeSpline::pointX(0, 3), 0.25);
    EXPECT_DOUBLE_EQ(FadeSpline::pointX(2, 3), 0.75);
    EXPECT_NEAR(s.evaluate(0.25), 0.8, 1e-6);
    EXPECT_NEAR(s.evaluate(0.5), 0.2, 1e-6);
    EXPECT_NEAR(s.evaluate(0.75), 0.6, 1e-6);
}

TEST(FadeSpline, PointsOnALineGiveTheLine)
{
    const auto s = spline({ 0.25f, 0.5f, 0.75f });
    for (double t = 0; t <= 1.0; t += 0.05) {
        EXPECT_NEAR(s.evaluate(t), t, 1e-6) << "t = " << t;
    }
}

TEST(FadeSpline, StaysWithinGainRange)
{
    // Steep jumps make Catmull-Rom overshoot: the gain is clamped
    const auto s = spline({ 1.0f, 0.0f, 1.0f, 0.0f });
    for (double t = 0; t <= 1.0; t += 0.01) {
        const double g = s.evaluate(t);
        EXPECT_GE(g, 0.0);
        EXPECT_LE(g, 1.0);
    }
}

TEST(FadeSpline, IsContinuousAtKnots)
{
    const auto s = spline({ 0.9f, 0.3f });
    for (int k = 1; k <= 2; ++k) {
        const double x = k / 3.0;
        EXPECT_NEAR(s.evaluate(x - 1e-7), s.evaluate(x + 1e-7), 1e-5);
    }
}

TEST(FadeSpline, SampledFromAFunction)
{
    const auto s = FadeSpline::sampled([](double t) { return t * t; }, 4);
    ASSERT_EQ(s.count, 4);
    EXPECT_NEAR(s.y[0], 0.04, 1e-6);
    EXPECT_NEAR(s.y[3], 0.64, 1e-6);
    // Count is clamped to [1, maxPoints]
    EXPECT_EQ(FadeSpline::sampled([](double t) { return t; }, 0).count, 1);
    EXPECT_EQ(FadeSpline::sampled([](double t) { return t; }, 99).count, FadeSpline::maxPoints);
}

TEST(FadeSpline, ResamplingKeepsTheShape)
{
    const auto s = FadeSpline::sampled([](double t) { return std::sin(t * 1.5707963); }, 5);
    const auto more = s.resampled(9);
    ASSERT_EQ(more.count, 9);
    for (double t = 0; t <= 1.0; t += 0.1) {
        EXPECT_NEAR(more.evaluate(t), s.evaluate(t), 0.02) << "t = " << t;
    }
    const auto fewer = s.resampled(4);
    EXPECT_EQ(fewer.count, 4);
}

TEST(FadeSpline, NearestPoint)
{
    const auto s = spline({ 0.1f, 0.2f, 0.3f }); // at 0.25, 0.5, 0.75
    EXPECT_EQ(s.nearestPoint(0.0), 0);
    EXPECT_EQ(s.nearestPoint(0.3), 0);
    EXPECT_EQ(s.nearestPoint(0.45), 1);
    EXPECT_EQ(s.nearestPoint(0.9), 2);
    EXPECT_EQ(FadeSpline().nearestPoint(0.5), -1);
}

TEST(FadeSpline, Equality)
{
    auto a = spline({ 0.5f, 0.6f });
    auto b = spline({ 0.5f, 0.6f });
    // Unused slots don't matter
    b.y[5] = 0.9f;
    EXPECT_EQ(a, b);
    b.y[1] = 0.7f;
    EXPECT_FALSE(a == b);
}
