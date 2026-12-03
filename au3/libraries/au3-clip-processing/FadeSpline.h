/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

// daw/main: custom fade curves, see `.ai/DECISIONS.md` (curve-adjustable fades)

#include <algorithm>
#include <array>
#include <cmath>

//! A fade shape drawn through `count` control points evenly spaced between the fade's ends.
//! The curve goes from gain 0 at `t == 0` (the silent end) to gain 1 at `t == 1` (the unfaded end), through
//! point `i` at `t == pointX(i, count)`, with gain `y[i]`, as a uniform Catmull-Rom spline clamped to [0, 1].
//! Fixed size and trivially copyable, so that the audio thread can read it without allocating.
struct FadeSpline {
    static constexpr int maxPoints = 16;
    static constexpr int defaultPoints = 1; // daw/main: one point to start; the wheel adds more

    int count = 0;
    std::array<float, maxPoints> y {};

    bool operator==(const FadeSpline& other) const
    {
        if (count != other.count) {
            return false;
        }
        for (int i = 0; i < count; ++i) {
            if (y[i] != other.y[i]) {
                return false;
            }
        }
        return true;
    }

    bool isValid() const { return count > 0 && count <= maxPoints; }

    //! Where control point `i` of `count` is, from 0 (silent end) to 1 (unfaded end)
    static double pointX(int i, int count) { return static_cast<double>(i + 1) / (count + 1); }

    //! The gain at `t`, 0 being the silent end and 1 the unfaded end. Linear when there are no points.
    double evaluate(double t) const
    {
        t = std::clamp(t, 0.0, 1.0);
        if (!isValid()) {
            return t;
        }
        const int segments = count + 1;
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

    //! `count` points sampled from `gain(t)`, e.g. to turn a preset fade type into a custom one
    template<typename Gain>
    static FadeSpline sampled(Gain&& gain, int count)
    {
        FadeSpline spline;
        spline.count = std::clamp(count, 1, maxPoints);
        for (int i = 0; i < spline.count; ++i) {
            spline.y[i] = static_cast<float>(std::clamp(gain(pointX(i, spline.count)), 0.0, 1.0));
        }
        return spline;
    }

    //! The same curve, as near as can be, through `newCount` evenly spaced points
    FadeSpline resampled(int newCount) const
    {
        const FadeSpline self = *this;
        return sampled([&self](double t) { return self.evaluate(t); }, newCount);
    }

    //! The control point nearest to `t`
    int nearestPoint(double t) const
    {
        if (!isValid()) {
            return -1;
        }
        const int i = static_cast<int>(std::lround(std::clamp(t, 0.0, 1.0) * (count + 1))) - 1;
        return std::clamp(i, 0, count - 1);
    }

private:
    //! Knot `k` of the curve: 0 is the silent end, `count + 1` the unfaded end; beyond them, mirrored
    double knot(int k) const
    {
        const int last = count + 1;
        if (k < 0) {
            return 2.0 * knot(0) - knot(1);
        }
        if (k > last) {
            return 2.0 * knot(last) - knot(last - 1);
        }
        if (k == 0) {
            return 0.0;
        }
        if (k == last) {
            return 1.0;
        }
        return y[k - 1];
    }
};
