/*
* Audacity: A Digital Audio Editor
*
* daw/main: per-track input sources (microphone / desktop audio) and record arm.
*/
#pragma once

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "context/iglobalcontext.h"
#include "audio/driver/iaudiodrivercontroller.h"
#include "au3wrap/au3types.h"

#include "../../irecordtrackinputs.h"

namespace au::record {
class Au3RecordTrackInputs : public IRecordTrackInputs, public muse::async::Asyncable, public muse::Contextable
{
    muse::GlobalInject<audio::IAudioDriverController> audioDriverController;
    muse::ContextInject<context::IGlobalContext> globalContext{ this };

public:
    explicit Au3RecordTrackInputs(const muse::modularity::ContextPtr& ctx);

    void init();

    TrackInput trackInput(trackedit::TrackId trackId) const override;
    void setTrackInput(trackedit::TrackId trackId, const TrackInput& input) override;

    bool isArmed(trackedit::TrackId trackId) const override;
    void setArmed(trackedit::TrackId trackId, bool armed) override;
    std::vector<trackedit::TrackId> armedTracks() const override;
    std::vector<trackedit::TrackId> armedNonAudioTracks() const override;

    muse::async::Channel<trackedit::TrackId> trackInputChanged() const override;

    std::vector<std::string> availableDevices(TrackInputKind kind) const override;
    std::string resolvedDevice(const TrackInput& input) const override;
    muse::async::Notification devicesChanged() const override;

private:
    au3::Au3Project* project() const;
    au3::Au3Track* findTrack(trackedit::TrackId trackId) const;

    mutable muse::async::Channel<trackedit::TrackId> m_trackInputChanged;
    muse::async::Notification m_devicesChanged;
};
}
