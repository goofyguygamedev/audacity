/*
* Audacity: A Digital Audio Editor
*
* daw/main: per-track input sources (microphone / desktop audio) and record arm.
*/
#pragma once

#include <string>
#include <vector>

#include "framework/global/async/channel.h"
#include "framework/global/async/notification.h"
#include "framework/global/modularity/imoduleinterface.h"

#include "trackedit/trackedittypes.h"
#include "trackinputtypes.h"

namespace au::record {
class IRecordTrackInputs : MODULE_EXPORT_INTERFACE
{
    INTERFACE_ID(IRecordTrackInputs)
public:
    virtual ~IRecordTrackInputs() = default;

    virtual TrackInput trackInput(trackedit::TrackId trackId) const = 0;
    virtual void setTrackInput(trackedit::TrackId trackId, const TrackInput& input) = 0;

    //! Armed tracks are what Record records into (when any track is armed)
    virtual bool isArmed(trackedit::TrackId trackId) const = 0;
    virtual void setArmed(trackedit::TrackId trackId, bool armed) = 0;
    virtual std::vector<trackedit::TrackId> armedTracks() const = 0;
    //! Armed tracks that aren't audio tracks (MIDI tracks): recorded by the miditrack module, not by Record
    virtual std::vector<trackedit::TrackId> armedNonAudioTracks() const = 0;

    //! Sent when a track's input or arm state changes
    virtual muse::async::Channel<trackedit::TrackId> trackInputChanged() const = 0;

    //! Connected devices suitable for a kind, as listed in audio setup
    virtual std::vector<std::string> availableDevices(TrackInputKind kind) const = 0;
    //! The device the input would record from now ("" if none is connected)
    virtual std::string resolvedDevice(const TrackInput& input) const = 0;
    //! Devices were plugged in or removed
    virtual muse::async::Notification devicesChanged() const = 0;
};
}
