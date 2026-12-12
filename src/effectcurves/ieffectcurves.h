/*
* Audacity: A Digital Audio Editor
*
* daw/main: effect curves on audio clips and MIDI loop boxes (ADR-0015).
*
* An effect curve is a track effect (a realtime effect state in the track's effect stack, with all of
* its usual settings) plus a dot curve on a clip or box that says how much of it is heard over time:
* 0 = dry, 1 = fully wet, and dry wherever no curve of it is. The curve is edited like a custom fade:
* drag a dot up or down, the wheel adds or removes dots.
*/
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "framework/global/async/notification.h"
#include "framework/global/modularity/imoduleinterface.h"

#include "trackedit/trackedittypes.h"

namespace au::effectcurves {
//! What carries a curve: an audio clip (`clipId`) or a MIDI loop box (`regionIndex`) of a track
struct EffectCurveOwner {
    trackedit::TrackId trackId = trackedit::INVALID_TRACK;
    int64_t clipId = -1;
    int regionIndex = -1;

    bool isClip() const { return clipId >= 0; }
    bool isRegion() const { return regionIndex >= 0; }
};

struct EffectCurveInfo {
    uint64_t curveId = 0;
    EffectCurveOwner owner;
    std::string effectName;  //!< empty when the effect was removed from the track's stack
    bool hasEffect = false;
    bool effectActive = true; //!< the effect's power switch in the effect stack
    double start = 0.0;       //!< the curve's range on the timeline, in seconds
    double end = 0.0;
    double visibleStart = 0.0; //!< the part of it inside its clip or box
    double visibleEnd = 0.0;
    std::vector<double> points; //!< amounts 0..1, evenly spaced from `start` to `end`
};

class IEffectCurves : MODULE_EXPORT_INTERFACE
{
    INTERFACE_ID(IEffectCurves)

public:
    virtual ~IEffectCurves() = default;

    //! The curves of an audio clip, or with `clipId < 0` the curves of all the MIDI boxes of the track
    virtual std::vector<EffectCurveInfo> curves(trackedit::TrackId trackId, int64_t clipId) const = 0;

    //! Adds `effectId` to the track's effect stack, driven by a new curve over the whole clip or box,
    //! and opens the effect's settings. One undo step.
    virtual bool addCurve(const EffectCurveOwner& owner, const std::string& effectId) = 0;
    //! Removes the curve; its effect too, unless another clip or box of the track still uses it. One undo step.
    virtual void removeCurve(const EffectCurveOwner& owner, uint64_t curveId) = 0;
    //! Reshapes a curve; heard at once (also during playback). `commit` makes the undo step.
    virtual void setCurvePoints(const EffectCurveOwner& owner, uint64_t curveId, const std::vector<double>& points, bool commit) = 0;
    //! Opens the settings window of the curve's effect
    virtual void showCurveEffect(trackedit::TrackId trackId, uint64_t curveId) = 0;

    //! Curves were added, removed or reshaped, or the project changed (undo, redo, other edits)
    virtual muse::async::Notification curvesChanged() const = 0;
};
}
