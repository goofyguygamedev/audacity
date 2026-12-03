/*
* Audacity: A Digital Audio Editor
*
* daw/main: per-track input sources (microphone / desktop audio) and record arm.
*/
#include "au3recordtrackinputs.h"

#include "au3-track/Track.h"
#include "au3-wave-track/WaveTrack.h"

#include "au3wrap/internal/domaccessor.h"

#include "au3trackinputattachment.h"
#include "au3-playable-track/PlayableTrack.h" // daw/main

using namespace au::record;
using namespace au::au3;

Au3RecordTrackInputs::Au3RecordTrackInputs(const muse::modularity::ContextPtr& ctx)
    : muse::Contextable(ctx)
{
}

void Au3RecordTrackInputs::init()
{
    if (audioDriverController()) {
        audioDriverController()->audioDeviceListChanged().onNotify(this, [this]() {
            m_devicesChanged.notify();
        });
    }
}

Au3Project* Au3RecordTrackInputs::project() const
{
    auto prj = globalContext()->currentProject();
    return prj ? reinterpret_cast<Au3Project*>(prj->au3ProjectPtr()) : nullptr;
}

Au3Track* Au3RecordTrackInputs::findTrack(trackedit::TrackId trackId) const
{
    Au3Project* prj = project();
    return prj ? DomAccessor::findTrack(*prj, Au3TrackId(trackId)) : nullptr;
}

TrackInput Au3RecordTrackInputs::trackInput(trackedit::TrackId trackId) const
{
    const Au3Track* track = findTrack(trackId);
    return track ? Au3TrackInputAttachment::Get(*track).input : TrackInput {};
}

void Au3RecordTrackInputs::setTrackInput(trackedit::TrackId trackId, const TrackInput& input)
{
    Au3Track* track = findTrack(trackId);
    if (!track) {
        return;
    }
    auto& attachment = Au3TrackInputAttachment::Get(*track);
    if (attachment.input == input) {
        return;
    }
    attachment.input = input;
    m_trackInputChanged.send(trackId);
}

bool Au3RecordTrackInputs::isArmed(trackedit::TrackId trackId) const
{
    const Au3Track* track = findTrack(trackId);
    return track && Au3TrackInputAttachment::Get(*track).armed;
}

void Au3RecordTrackInputs::setArmed(trackedit::TrackId trackId, bool armed)
{
    Au3Track* track = findTrack(trackId);
    if (!track || !dynamic_cast<PlayableTrack*>(track)) {
        return; // daw/main: audio and MIDI tracks record; label tracks don't
    }
    auto& attachment = Au3TrackInputAttachment::Get(*track);
    if (attachment.armed == armed) {
        return;
    }
    attachment.armed = armed;
    m_trackInputChanged.send(trackId);
}

std::vector<au::trackedit::TrackId> Au3RecordTrackInputs::armedTracks() const
{
    std::vector<trackedit::TrackId> result;
    Au3Project* prj = project();
    if (!prj) {
        return result;
    }
    for (const Au3WaveTrack* track : Au3TrackList::Get(*prj).Any<const Au3WaveTrack>()) {
        if (Au3TrackInputAttachment::Get(*track).armed) {
            result.push_back(track->GetId());
        }
    }
    return result;
}

std::vector<au::trackedit::TrackId> Au3RecordTrackInputs::armedNonAudioTracks() const
{
    std::vector<trackedit::TrackId> result;
    Au3Project* prj = project();
    if (!prj) {
        return result;
    }
    for (const Au3Track* track : Au3TrackList::Get(*prj)) {
        if (!dynamic_cast<const Au3WaveTrack*>(track) && Au3TrackInputAttachment::Get(*track).armed) {
            result.push_back(track->GetId());
        }
    }
    return result;
}

muse::async::Channel<au::trackedit::TrackId> Au3RecordTrackInputs::trackInputChanged() const
{
    return m_trackInputChanged;
}

std::vector<std::string> Au3RecordTrackInputs::availableDevices(TrackInputKind kind) const
{
    if (!audioDriverController()) {
        return {};
    }
    return devicesForKind(kind, audioDriverController()->inputDevices());
}

std::string Au3RecordTrackInputs::resolvedDevice(const TrackInput& input) const
{
    if (!audioDriverController()) {
        return {};
    }
    const audio::AudioConfiguration config = audioDriverController()->configuration();
    if (input.kind == TrackInputKind::Default) {
        return config.inputDevice.value_or(audioDriverController()->systemDefaultInputDevice(config.api));
    }
    const std::string output = config.outputDevice.value_or(audioDriverController()->systemDefaultOutputDevice(config.api));
    return resolveInputDevice(input, audioDriverController()->inputDevices(),
                              audioDriverController()->systemDefaultInputDevice(config.api), output);
}

muse::async::Notification Au3RecordTrackInputs::devicesChanged() const
{
    return m_devicesChanged;
}
