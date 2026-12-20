/*
* Audacity: A Digital Audio Editor
*
* daw/main: converts one part (melody, bass, chords or drums) of an audio track to a new MIDI track (ADR-0029)
*/
#pragma once

#include "framework/global/async/channel.h"
#include "framework/global/modularity/imoduleinterface.h"
#include "framework/global/types/ret.h"

#include "trackedit/trackedittypes.h"

#include "transcriptiontypes.h"

namespace au::songtomidi {
//! Longest range converted at once, to bound the memory it takes
constexpr double MAX_CONVERT_SECONDS = 15.0 * 60.0;

class IAudioToMidi : MODULE_EXPORT_INTERFACE
{
    INTERFACE_ID(IAudioToMidi)
public:
    virtual ~IAudioToMidi() = default;

    //! Starts converting [start, end) of the track in the background. The project beat is filled in from the project.
    //! If it starts, finished() follows, unless it's cancelled
    virtual muse::Ret start(trackedit::TrackId trackId, double start, double end, TranscribeSettings settings) = 0;
    virtual void cancel() = 0;
    virtual bool isRunning() const = 0;

    virtual muse::async::Channel<double> progressChanged() const = 0; //!< 0..1
    //! Ok: the new MIDI track is in the project (one undo step). Else the text says why not
    virtual muse::async::Channel<muse::Ret> finished() const = 0;
};
}
