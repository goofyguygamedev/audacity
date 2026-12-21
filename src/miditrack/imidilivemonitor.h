/*
* Audacity: A Digital Audio Editor
*
* daw/main: which MIDI track plays live right now (the keyboard, and the voice: ADR-0030).
*/
#pragma once

#include "framework/global/async/notification.h"
#include "framework/global/modularity/imoduleinterface.h"

#include "trackedit/trackedittypes.h"

namespace au::miditrack {
class IMidiLiveMonitor : MODULE_CONTEXT_INTERFACE
{
    INTERFACE_ID(IMidiLiveMonitor)
public:
    virtual ~IMidiLiveMonitor() = default;

    //! The highlighted MIDI track whose sound the live synth plays, INVALID_TRACK when none (also
    //! while a sampler preview sound takes over the keyboard)
    virtual trackedit::TrackId monitoredTrack() const = 0;
    //! Sent after the monitored track changed and its sound was set on the live synth
    virtual muse::async::Notification monitoredTrackChanged() const = 0;
};
}
