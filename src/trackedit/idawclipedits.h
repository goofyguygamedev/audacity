/*
* Audacity: A Digital Audio Editor
*/
#pragma once

// daw/main: clip edits of the DAW fork (curve-adjustable fades, loop-extend handle), see `.ai/DECISIONS.md`.
// A service of its own rather than more methods on ITrackeditInteraction, to keep upstream interfaces and mocks as they are.

#include <vector>

#include "framework/global/modularity/imoduleinterface.h"

#include "trackedittypes.h"
#include "dom/clip.h"

namespace au::trackedit {
class IDawClipEdits : MODULE_EXPORT_INTERFACE
{
    INTERFACE_ID(IDawClipEdits)

public:
    virtual ~IDawClipEdits() = default;

    //! Makes the fade on `side` a custom one, shaped by `points` (gains in [0, 1], evenly spaced from the silent end).
    //! When `completed`, an undo step is pushed, "Changed fade curve".
    virtual bool setClipFadeCurve(const ClipKey& clipKey, ClipSide side, const std::vector<double>& points, bool completed) = 0;

    //! One loop of the clip, in seconds: what the loop handle repeats
    virtual secs_t clipLoopDuration(const ClipKey& clipKey) const = 0;

    //! How long the clip may get, from its play start, before running into the next clip of its track
    //! (infinity when there's none)
    virtual secs_t maxClipLoopLength(const ClipKey& clipKey) const = 0;

    //! Repeats the clip's loop until the clip is `length` long (the last repeat possibly partial), as one undo
    //! step, "Extend loop". Also shortens the clip, down to one loop.
    virtual bool extendClipLoop(const ClipKey& clipKey, secs_t length) = 0;
};
}
