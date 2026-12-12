/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

// daw/main: effect curves, see `.ai/DECISIONS.md` (ADR-0015, effect curves)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

//! The shape of an effect curve: how much of an effect is heard (0 = dry, 1 = fully wet) across the
//! curve's range. Unlike a fade (`FadeSpline`), both ends are free: control point `i` of `n` sits at
//! `t == i / (n - 1)`, and the curve through them is a uniform Catmull-Rom spline clamped to [0, 1].
//! Main thread only: the audio thread reads tables sampled from it (see `EffectCurveSchedule`).
namespace effectcurve {
constexpr int minPoints = 2;
constexpr int maxPoints = 16;

//! A new curve: silent at both ends, fully wet in the middle
inline std::vector<double> defaultPoints() { return { 0.0, 1.0, 0.0 }; }

inline bool isValid(const std::vector<double>& points)
{
    return static_cast<int>(points.size()) >= minPoints && static_cast<int>(points.size()) <= maxPoints;
}

//! Where control point `i` of `count` is, from 0 to 1
inline double pointX(int i, int count) { return count > 1 ? static_cast<double>(i) / (count - 1) : 0.0; }

//! The amount at `t`, from 0 (start of the curve's range) to 1 (its end)
inline double evaluate(const std::vector<double>& points, double t)
{
    const int n = static_cast<int>(points.size());
    if (n == 0) {
        return 0.0;
    }
    if (n == 1) {
        return std::clamp(points[0], 0.0, 1.0);
    }
    t = std::clamp(t, 0.0, 1.0);
    auto knot = [&points, n](int k) {
        if (k < 0) {
            return 2.0 * points[0] - points[1];
        }
        if (k >= n) {
            return 2.0 * points[n - 1] - points[n - 2];
        }
        return points[k];
    };
    const int segments = n - 1;
    const double pos = t * segments;
    const int i = std::min(static_cast<int>(std::floor(pos)), segments - 1);
    const double u = pos - i;
    const double p0 = knot(i - 1);
    const double p1 = knot(i);
    const double p2 = knot(i + 1);
    const double p3 = knot(i + 2);
    const double v = 0.5 * (2.0 * p1
                            + (p2 - p0) * u
                            + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * u * u
                            + (3.0 * (p1 - p2) + p3 - p0) * u * u * u);
    return std::clamp(v, 0.0, 1.0);
}

//! The same curve, as near as can be, through `count` evenly spaced points
inline std::vector<double> resampled(const std::vector<double>& points, int count)
{
    count = std::clamp(count, minPoints, maxPoints);
    std::vector<double> result(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        result[static_cast<size_t>(i)] = evaluate(points, pointX(i, count));
    }
    return result;
}

//! The control point nearest to `t`
inline int nearestPoint(const std::vector<double>& points, double t)
{
    const int n = static_cast<int>(points.size());
    if (n == 0) {
        return -1;
    }
    if (n == 1) {
        return 0;
    }
    return std::clamp(static_cast<int>(std::lround(std::clamp(t, 0.0, 1.0) * (n - 1))), 0, n - 1);
}

//! `count` amounts sampled evenly between `t0` and `t1` (both included), for the audio thread
inline std::vector<float> sampleTable(const std::vector<double>& points, double t0, double t1, size_t count)
{
    count = std::max<size_t>(count, 2);
    std::vector<float> table(count);
    for (size_t i = 0; i < count; ++i) {
        const double t = t0 + (t1 - t0) * static_cast<double>(i) / static_cast<double>(count - 1);
        table[i] = static_cast<float>(evaluate(points, t));
    }
    return table;
}

//! Space-separated amounts
inline std::string toString(const std::vector<double>& points)
{
    std::string result;
    char buffer[32];
    for (size_t i = 0; i < points.size(); ++i) {
        std::snprintf(buffer, sizeof(buffer), i == 0 ? "%.6g" : " %.6g", points[i]);
        result += buffer;
    }
    return result;
}

//! Parses `toString`'s output (any whitespace or ':' between the values). Empty when invalid.
inline std::vector<double> fromString(std::string_view text)
{
    std::vector<double> points;
    std::string str(text);
    for (char& c : str) {
        if (c == ':') {
            c = ' ';
        }
    }
    const char* p = str.c_str();
    char* end = nullptr;
    while (true) {
        const double value = std::strtod(p, &end);
        if (end == p) {
            break;
        }
        points.push_back(std::clamp(value, 0.0, 1.0));
        p = end;
    }
    if (!isValid(points)) {
        return {};
    }
    return points;
}
}
