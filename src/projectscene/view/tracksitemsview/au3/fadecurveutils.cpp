/*
 * Audacity: A Digital Audio Editor
 */
#include "fadecurveutils.h"

// daw/main

#include <algorithm>

#include "au3-clip-processing/ClipFades.h"
#include "au3-clip-processing/FadeSpline.h"

namespace {
::FadeType au3FadeTypeOf(au::trackedit::FadeType type)
{
    using T = au::trackedit::FadeType;
    switch (type) {
    case T::Exponential: return ::FadeType::Exponential;
    case T::Logarithmic: return ::FadeType::Logarithmic;
    case T::SquareRoot: return ::FadeType::SquareRoot;
    case T::EqualPower: return ::FadeType::EqualPower;
    case T::SCurve: return ::FadeType::SCurve;
    case T::Linear:
    case T::Custom:
    default: return ::FadeType::Linear;
    }
}

FadeSpline toSpline(const std::vector<double>& points)
{
    FadeSpline spline;
    spline.count = std::min<int>(static_cast<int>(points.size()), FadeSpline::maxPoints);
    for (int i = 0; i < spline.count; ++i) {
        spline.y[i] = static_cast<float>(std::clamp(points[i], 0.0, 1.0));
    }
    return spline;
}

std::vector<double> toPoints(const FadeSpline& spline)
{
    return std::vector<double>(spline.y.begin(), spline.y.begin() + std::max(0, spline.count));
}
}

namespace au::projectscene::fadecurve {
int maxPoints()
{
    return FadeSpline::maxPoints;
}

std::vector<double> presetCurve(trackedit::FadeType type, int count)
{
    const ::FadeType au3Type = au3FadeTypeOf(type);
    return toPoints(FadeSpline::sampled([au3Type](double t) { return ClipFades::fadeGain(au3Type, t); }, count));
}

std::vector<double> resampled(const std::vector<double>& points, int count)
{
    return toPoints(toSpline(points).resampled(count));
}

int nearestPoint(const std::vector<double>& points, double t)
{
    return toSpline(points).nearestPoint(t);
}
}
