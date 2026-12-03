/*
* Audacity: A Digital Audio Editor
*/
#pragma once

#include <vector>

#include "global/types/string.h"
#include "../trackedittypes.h"

namespace au::trackedit {
using ClipVersion = int64_t;

enum class FadeType {
    Linear,
    Exponential,
    Logarithmic,
    SquareRoot,
    EqualPower,
    SCurve,
    Custom, // daw/main: shaped by `Clip::fadeInCurve` / `fadeOutCurve`
};

constexpr FadeType defaultFadeType = FadeType::SCurve;

enum class ClipSide {
    Left,
    Right,
};

struct Clip {
    ClipKey key;
    ClipVersion clipVersion = -1;

    muse::String title;
    ClipColorIndex colorIndex = CLIP_COLOR_INDEX_NONE;
    bool isAutoColor = true;
    int groupId = -1;
    double startTime = 0.0;
    double endTime = 0.0;
    bool stereo = false;

    int pitch = 0;
    double speed = 0.0;
    bool optimizeForVoice = false;

    bool stretchToMatchTempo = false;

    double fadeInDuration = 0.0;
    double fadeOutDuration = 0.0;
    FadeType fadeInType = defaultFadeType;
    FadeType fadeOutType = defaultFadeType;

    // daw/main: the control points of `FadeType::Custom` fades, evenly spaced from the silent end (gains in [0, 1])
    std::vector<double> fadeInCurve;
    std::vector<double> fadeOutCurve;
    // daw/main: one loop of a clip extended by its loop handle, else the clip's whole length
    double loopDuration = 0.0;

    inline bool isValid() const { return key.isValid(); }
};

using Clips = std::vector<Clip>;
}
