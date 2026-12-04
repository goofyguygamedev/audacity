/*
* Audacity: A Digital Audio Editor
*/
#include "recordcontroller.h"

#include <algorithm>

#include "framework/global/translation.h"

#include "../recordcommands.h"
#include "miditrack/miditrackcommands.h" // daw/main
#include "trackedit/itrackeditproject.h" // daw/main

using namespace muse;
using namespace au::record;
using namespace muse::async;
using namespace muse::rcommand;

void RecordController::init()
{
    auto cd = commandDispatcher();
    cd->onRequest(this, RECORD_START_COMMAND, [this]() { return toggleRecord(); });
    cd->onRequest(this, RECORD_ON_NEW_TRACK_COMMAND, [this]() { return recordOnNewTrack(); });
    cd->onRequest(this, RECORD_SECOND_CHOICE_COMMAND, [this]() { return toggleRecordSecondChoice(); });
    cd->onRequest(this, RECORD_PAUSE_COMMAND, [this]() { return pause(); });
    cd->onRequest(this, RECORD_STOP_COMMAND, [this]() { return stop(); });
    cd->onRequest(this, RECORD_TOGGLE_MIC_METERING_COMMAND, [this]() { return toggleMicMetering(); });
    cd->onRequest(this, RECORD_TOGGLE_INPUT_MONITORING_COMMAND, [this]() { return toggleInputMonitoring(); });
    cd->onRequest(this, RECORD_LEAD_IN_RECORDING_COMMAND, [this]() { return leadInRecording(); });
    cd->onRequest(this, RECORD_TIMED_RECORDING_COMMAND, [this]() { return timedRecordingScenario()->openSetup(); });
    cd->onRequest(this, RECORD_TOGGLE_SOUND_ACTIVATED_RECORDING_COMMAND, [this]() { return toggleSoundActivatedRecording(); });
    cd->onRequest(this, RECORD_SET_SOUND_ACTIVATION_LEVEL_COMMAND, [this]() { return openSoundActivationLevelDialog(); });
    // daw/main
    cd->onRequest(this, RECORD_NEW_MICROPHONE_TRACK_COMMAND, [this]() { return newInputTrack(TrackInputKind::Microphone); });
    cd->onRequest(this, RECORD_NEW_DESKTOP_TRACK_COMMAND, [this]() { return newInputTrack(TrackInputKind::Desktop); });

    playbackController()->isPlayingChanged().onNotify(this, [this]() {
        m_isRecordAllowedChanged.notify();
    });

    record()->recordPositionChanged().onReceive(this, [this](const muse::secs_t&) {
        if (m_currentRecordStatus == RecordStatus::LeadIn) {
            setCurrentRecordStatus(RecordStatus::Running);
        }
    });

    record()->recordingFinished().onNotify(this, [this]() {
        if (isRecording()) {
            setCurrentRecordStatus(RecordStatus::Stopped);
        }
    });

    globalContext()->currentProjectChanged().onNotify(this, [this]() {
        onProjectChanged();
    });
}

void RecordController::deinit()
{
}

bool RecordController::isRecordAllowed() const
{
    return !playbackController()->isPlaying();
}

Notification RecordController::isRecordAllowedChanged() const
{
    return m_isRecordAllowedChanged;
}

bool RecordController::isRecording() const
{
    return m_currentRecordStatus == RecordStatus::Running
           || m_currentRecordStatus == RecordStatus::Paused
           || m_currentRecordStatus == RecordStatus::LeadIn;
}

const std::vector<au::trackedit::ClipKey>& RecordController::recordingClipKeys() const
{
    return record()->recordingClipKeys();
}

Notification RecordController::isRecordingChanged() const
{
    return m_isRecordingChanged;
}

Ret RecordController::toggleRecord()
{
    return toggleRecord(configuration()->recordOnNewTrack());
}

Ret RecordController::toggleRecordSecondChoice()
{
    return toggleRecord(!configuration()->recordOnNewTrack());
}

Ret RecordController::toggleRecord(bool onNewTrack)
{
    if (m_currentRecordStatus == RecordStatus::Paused) {
        return resume();
    }

    if (isRecording()) {
        return stop();
    }

    // daw/main: nothing armed and the highlighted track is a MIDI track: arm it, so Record
    // records into it instead of adding a new audio track
    if (trackInputs() && trackInputs()->armedTracks().empty() && trackInputs()->armedNonAudioTracks().empty()) {
        const trackedit::TrackId midiTrack = implicitMidiRecordingTrack();
        if (midiTrack != trackedit::INVALID_TRACK) {
            trackInputs()->setArmed(midiTrack, true);
        }
    }

    // daw/main: only MIDI tracks armed: a MIDI take (the song plays, nothing is recorded from the
    // audio input). The miditrack module records it and stops it on the next Record.
    if (trackInputs() && trackInputs()->armedTracks().empty() && !trackInputs()->armedNonAudioTracks().empty()) {
        commandDispatcher()->dispatch(miditrack::MIDITRACK_RECORD_TAKE_COMMAND);
        return make_ok();
    }

    // daw/main: armed tracks win over "record on new track"
    if (onNewTrack && trackInputs() && !trackInputs()->armedTracks().empty()) {
        onNewTrack = false;
    }

    return onNewTrack ? startWithNewTrack() : start();
}

// daw/main: the focused track if it is a MIDI track; with no focus, the selected MIDI track when no
// audio track is selected too. INVALID_TRACK otherwise.
au::trackedit::TrackId RecordController::implicitMidiRecordingTrack() const
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project) {
        return trackedit::INVALID_TRACK;
    }
    const std::vector<trackedit::Track> tracks = project->trackList();
    const auto typeOf = [&tracks](trackedit::TrackId id) {
        const auto it = std::find_if(tracks.begin(), tracks.end(), [id](const trackedit::Track& t) { return t.id == id; });
        return it == tracks.end() ? trackedit::TrackType::Undefined : it->type;
    };

    const trackedit::TrackId focused = trackNavigationController() ? trackNavigationController()->focusedTrack()
                                       : trackedit::INVALID_TRACK;
    const trackedit::TrackType focusedType = typeOf(focused);
    if (focusedType == trackedit::TrackType::Midi) {
        return focused;
    }
    if (focusedType != trackedit::TrackType::Undefined) {
        return trackedit::INVALID_TRACK; // an audio or label track has the focus
    }

    trackedit::TrackId midi = trackedit::INVALID_TRACK;
    for (const trackedit::TrackId id : selectionController()->selectedTracks()) {
        const trackedit::TrackType type = typeOf(id);
        if (type == trackedit::TrackType::Mono || type == trackedit::TrackType::Stereo) {
            return trackedit::INVALID_TRACK;
        }
        if (type == trackedit::TrackType::Midi && midi == trackedit::INVALID_TRACK) {
            midi = id;
        }
    }
    return midi;
}

// daw/main: a mono track for a microphone, or a stereo track for desktop audio, armed and ready
Ret RecordController::newInputTrack(TrackInputKind kind)
{
    auto project = globalContext()->currentTrackeditProject();
    if (!project || !trackInputs()) {
        return make_ret(Ret::Code::InternalError);
    }

    const bool desktop = kind == TrackInputKind::Desktop;
    const auto before = project->trackIdList();
    const bool created = desktop ? trackeditInteraction()->newStereoTrack() : trackeditInteraction()->newMonoTrack();
    if (!created) {
        return make_ret(Ret::Code::InternalError);
    }

    trackedit::TrackId newTrack = trackedit::INVALID_TRACK;
    for (const trackedit::TrackId id : project->trackIdList()) {
        if (std::find(before.begin(), before.end(), id) == before.end()) {
            newTrack = id;
        }
    }
    if (newTrack == trackedit::INVALID_TRACK) {
        return make_ret(Ret::Code::InternalError);
    }

    trackInputs()->setTrackInput(newTrack, TrackInput { kind, std::string() });
    trackInputs()->setArmed(newTrack, true);
    trackeditInteraction()->changeTrackTitle(newTrack, desktop
                                             //: Default name of a new track that records desktop (system) audio
                                             ? muse::mtrc("record", "Desktop audio")
                                             //: Default name of a new track that records from a microphone
                                             : muse::mtrc("record", "Microphone"));

    if (trackInputs()->resolvedDevice(TrackInput { kind, std::string() }).empty()) {
        interactive()->warning(desktop
                               ? muse::trc("record", "No desktop audio device found")
                               : muse::trc("record", "No microphone found"),
                               desktop
                               ? muse::trc("record", "Desktop audio capture needs the Windows WASAPI audio host. "
                                                     "Choose it in audio setup, then pick the device in the track header.")
                               : muse::trc("record", "Connect a microphone; the track will use it automatically."));
    }
    return make_ok();
}

Ret RecordController::recordOnNewTrack()
{
    if (isRecording()) {
        return stop();
    }

    return startWithNewTrack();
}

Ret RecordController::start()
{
    IF_ASSERT_FAILED(record()) {
        return make_ret(Ret::Code::InternalError);
    }

    stopPlaybackIfPaused();

    Ret ret = record()->start();
    if (!ret) {
        //: Title of an error dialog
        interactive()->error(muse::trc("record", "Recording error"), ret.text());
        return ret;
    }

    setCurrentRecordStatus(RecordStatus::Running);
    return make_ok();
}

Ret RecordController::startWithNewTrack()
{
    IF_ASSERT_FAILED(record()) {
        return make_ret(Ret::Code::InternalError);
    }

    stopPlaybackIfPaused();

    const int recordingChannels = std::max(1, audioDriverController()->configuration().inputChannels);

    au::trackedit::TrackIdList newTracks;
    if (recordingChannels == 2) {
        newTracks.push_back(tracksInteraction()->addWaveTrack(2));
    } else {
        for (int i = 0; i < recordingChannels; ++i) {
            newTracks.push_back(tracksInteraction()->addWaveTrack(1));
        }
    }

    selectionController()->setSelectedTracks(newTracks);
    trackNavigationController()->setFocus(trackedit::TrackFocus::track(newTracks.front()));

    Ret ret = record()->start();
    if (!ret) {
        trackeditInteraction()->deleteTracks(newTracks);
        interactive()->error(muse::trc("record", "Recording error"), ret.text());
        return ret;
    }

    setCurrentRecordStatus(RecordStatus::Running);
    return make_ok();
}

Ret RecordController::pause()
{
    IF_ASSERT_FAILED(record()) {
        return make_ret(Ret::Code::InternalError);
    }

    if (m_currentRecordStatus == RecordStatus::Paused) {
        return resume();
    }

    Ret ret = record()->pause();
    if (!ret) {
        interactive()->error(muse::trc("record", "Recording error"), ret.text());
        return ret;
    }

    setCurrentRecordStatus(RecordStatus::Paused);
    return make_ok();
}

Ret RecordController::resume()
{
    IF_ASSERT_FAILED(record()) {
        return make_ret(Ret::Code::InternalError);
    }

    Ret ret = record()->resume();
    if (!ret) {
        interactive()->error(muse::trc("record", "Recording error"), ret.text());
        return ret;
    }

    setCurrentRecordStatus(RecordStatus::Running);
    return make_ok();
}

Ret RecordController::stop()
{
    IF_ASSERT_FAILED(record()) {
        return make_ret(Ret::Code::InternalError);
    }

    Ret ret = record()->stop();
    if (!ret) {
        interactive()->error(muse::trc("record", "Recording error"), ret.text());
        return ret;
    }

    setCurrentRecordStatus(RecordStatus::Stopped);
    return make_ok();
}

Ret RecordController::leadInRecording()
{
    IF_ASSERT_FAILED(record()) {
        return make_ret(Ret::Code::InternalError);
    }

    stopPlaybackIfPaused();

    // Store the recording start position before starting;
    // recording always starts from the current playhead position
    m_leadInRecordingStartTime = globalContext()->playbackState()->playbackPosition();

    Ret ret = record()->leadInRecording();
    if (!ret) {
        interactive()->error(muse::trc("record", "Lead-in Recording error"), ret.text());
        return ret;
    }

    m_leadInRecordingTrackIds = record()->recordingTrackIds();
    setCurrentRecordStatus(RecordStatus::LeadIn);
    return make_ok();
}

void RecordController::stopPlaybackIfPaused()
{
    //! NOTE: recording from a paused playback state must start immediately from
    //! the playhead; stop playback first so that the paused stream is released
    //! and the engine pause flag is cleared
    if (playbackController()->isPaused()) {
        playbackController()->stop();
    }
}

Ret RecordController::toggleMicMetering()
{
    configuration()->setIsMicMeteringOn(!configuration()->isMicMeteringOn());
    return make_ok();
}

muse::async::Notification RecordController::isMicMeteringOnChanged() const
{
    return configuration()->isMicMeteringOnChanged();
}

bool RecordController::isMicMeteringOn() const
{
    return configuration()->isMicMeteringOn();
}

Ret RecordController::toggleInputMonitoring()
{
    configuration()->setIsInputMonitoringOn(!configuration()->isInputMonitoringOn());
    return make_ok();
}

muse::async::Notification RecordController::isInputMonitoringOnChanged() const
{
    return configuration()->isInputMonitoringOnChanged();
}

bool RecordController::isInputMonitoringOn() const
{
    return configuration()->isInputMonitoringOn();
}

Ret RecordController::toggleSoundActivatedRecording()
{
    if (isRecording()) {
        return make_ret(Ret::Code::NotAllowed);
    }

    configuration()->setIsSoundActivatedRecordingOn(!configuration()->isSoundActivatedRecordingOn());
    return make_ok();
}

Ret RecordController::openSoundActivationLevelDialog()
{
    if (isRecording()) {
        return make_ret(Ret::Code::NotAllowed);
    }

    interactive()->open("audacity://record/sound-activation-level");
    return make_ok();
}

bool RecordController::isLeadInRecording() const
{
    return m_currentRecordStatus == RecordStatus::LeadIn;
}

muse::async::Notification RecordController::isLeadInRecordingChanged() const
{
    return m_isRecordingChanged;
}

muse::secs_t RecordController::leadInRecordingStartTime() const
{
    return m_leadInRecordingStartTime;
}

std::vector<au::trackedit::TrackId> RecordController::leadInRecordingTrackIds() const
{
    return m_leadInRecordingTrackIds;
}

void RecordController::setCurrentRecordStatus(RecordStatus status)
{
    if (m_currentRecordStatus == status) {
        return;
    }

    // Clear lead-in data when leaving LeadIn state
    if (m_currentRecordStatus == RecordStatus::LeadIn && status != RecordStatus::LeadIn) {
        m_leadInRecordingTrackIds.clear();
    }

    m_currentRecordStatus = status;
    m_isRecordingChanged.notify();
}

void RecordController::onProjectChanged()
{
    au::project::IAudacityProjectPtr prj = globalContext()->currentProject();
    if (prj) {
        prj->aboutCloseBegin().onNotify(this, [this]() {
            stop();
        });
    }
}
