/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

// daw/main: the loop-extend handle of audio clips, see `.ai/DECISIONS.md`

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

namespace au::projectscene::cliploop {
constexpr double noLimit = std::numeric_limits<double>::infinity();

//! How long a looped clip becomes when its loop handle is dragged so that the clip would end `rawLength` seconds
//! after its play start, `clipStart`.
//! - Without `snapToGrid` (snapping off): a whole number of loops, at least one.
//! - With `snapToGrid` (snapping on, maps a time to the nearest grid time): the clip ends on the grid, the last repeat
//!   possibly partial, but it's never shorter than one loop.
//! Never longer than `maxLength` (e.g. up to the next clip), but always at least one loop.
inline double loopLength(double rawLength, double loopUnit, double clipStart, double maxLength,
                         const std::function<double(double)>& snapToGrid = {})
{
    if (!(loopUnit > 0.0)) {
        return std::max(0.0, rawLength);
    }
    // Tolerance for floating-point loop multiples
    const double eps = loopUnit * 1e-9;
    const double limit = std::max(loopUnit, maxLength);

    if (!snapToGrid) {
        double repeats = std::max(1.0, std::round(rawLength / loopUnit));
        const double maxRepeats = std::max(1.0, std::floor((limit + eps) / loopUnit));
        repeats = std::min(repeats, maxRepeats);
        return repeats * loopUnit;
    }

    const double end = snapToGrid(clipStart + rawLength);
    return std::clamp(end - clipStart, loopUnit, limit);
}

//! How many repeats, the last one possibly partial, make `length`
inline int repeatCount(double length, double loopUnit)
{
    if (!(loopUnit > 0.0) || !(length > 0.0)) {
        return 1;
    }
    return std::max(1, static_cast<int>(std::ceil(length / loopUnit - 1e-9)));
}

//! Snaps to a regular grid of `step` seconds starting at 0, e.g. for tests
inline std::function<double(double)> regularGrid(double step)
{
    return [step](double t) { return step > 0.0 ? std::round(t / step) * step : t; };
}
}
