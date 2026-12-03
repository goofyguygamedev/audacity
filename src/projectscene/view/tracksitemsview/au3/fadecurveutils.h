/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

// daw/main: curve-adjustable fades. The au3 spline math, behind a header free of au3 types.

#include <vector>

#include "trackedit/dom/clip.h"

namespace au::projectscene::fadecurve {
constexpr int defaultPoints = 1; // daw/main: a fade starts as one point; the wheel adds more
int maxPoints();

//! `count` control points that draw the preset fade `type` (or a straight line for Custom)
std::vector<double> presetCurve(trackedit::FadeType type, int count);
//! The same curve through `count` evenly spaced points
std::vector<double> resampled(const std::vector<double>& points, int count);
//! The control point nearest to `t` (0 is the silent end), or -1 if there are none
int nearestPoint(const std::vector<double>& points, double t);
}
