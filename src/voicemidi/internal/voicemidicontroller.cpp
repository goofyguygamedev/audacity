/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030)
*/
#include "voicemidicontroller.h"

#include "voiceinput.h"

using namespace au::voicemidi;

void VoiceMidiController::init()
{
    if (liveMonitor()) {
        liveMonitor()->monitoredTrackChanged().onNotify(this, [this]() { update(); });
    }
    if (trackInputs()) {
        trackInputs()->trackInputChanged().onReceive(this, [this](trackedit::TrackId) { update(); });
        trackInputs()->devicesChanged().onNotify(this, [this]() { update(); });
    }
    if (midiTrackNotes()) {
        midiTrackNotes()->trackLocksChanged().onReceive(this, [this](trackedit::TrackId) { updateSongKey(); });
    }
    if (trackPlaybackControl()) {
        trackPlaybackControl()->muteOrSoloChanged().onReceive(this, [this](long) { updateSilenced(); });
    }
    if (globalContext()) {
        globalContext()->currentTrackeditProjectChanged().onNotify(this, [this]() {
            subscribeToProject();
            updateSongKey();
        });
    }
    subscribeToProject();

    // Sung notes reach the recorder within 10 ms; their times say when they were sung
    m_deliverTimer.setInterval(10);
    QObject::connect(&m_deliverTimer, &QTimer::timeout, [this]() { deliverSungNotes(); });
    update();
}

void VoiceMidiController::deliverSungNotes()
{
    if (!m_input) {
        return;
    }
    m_sung.clear();
    if (m_input->takeSungNotes(m_sung) == 0) {
        return;
    }
    if (!midiRecorder() || !midiRecorder()->isRecording()) {
        return;
    }
    for (const SungNote& n : m_sung) {
        midiRecorder()->addVoiceNote(n.pitch, n.velocity, n.secondsAgo);
    }
}

void VoiceMidiController::subscribeToProject()
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project) {
        return;
    }
    project->musicalKeyChanged().onReceive(this, [this](const trackedit::MusicalKey&) { updateSongKey(); },
                                           muse::async::Asyncable::Mode::SetReplace);
}

void VoiceMidiController::updateSongKey()
{
    if (!m_input) {
        return;
    }
    int tonic = -1;
    bool minor = false;
    const trackedit::TrackId track = liveMonitor() ? liveMonitor()->monitoredTrack() : trackedit::INVALID_TRACK;
    if (track != trackedit::INVALID_TRACK && midiTrackNotes()) {
        const miditrack::TrackMusic music = midiTrackNotes()->trackMusic(track);
        tonic = music.tonic;
        minor = music.minor;
    }
    if (tonic < 0) {
        const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
        if (project) {
            const trackedit::MusicalKey key = project->musicalKey();
            tonic = key.isSet() ? key.tonic : -1;
            minor = key.minor;
        }
    }
    m_input->setSongKey(tonic, minor);
}

void VoiceMidiController::updateSilenced()
{
    if (!m_input) {
        return;
    }
    const trackedit::TrackId track = liveMonitor() ? liveMonitor()->monitoredTrack() : trackedit::INVALID_TRACK;
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    const auto control = trackPlaybackControl();
    bool silenced = false;
    if (track != trackedit::INVALID_TRACK && project && control) {
        // The same rule as playback: muted is silent; with any track soloed, only soloed tracks sound
        bool anySolo = false;
        for (const trackedit::TrackId id : project->trackIdList()) {
            if (control->solo(id)) {
                anySolo = true;
                break;
            }
        }
        silenced = control->muted(track) || (anySolo && !control->solo(track));
    }
    m_input->setSilenced(silenced);
}

void VoiceMidiController::deinit()
{
    m_deliverTimer.stop();
    if (m_running && m_input) {
        m_input->stop();
    }
    m_running = false;
    m_device.clear();
}

void VoiceMidiController::update()
{
    if (!m_input || !liveMonitor() || !trackInputs()) {
        return;
    }
    updateSongKey();
    updateSilenced();
    const trackedit::TrackId track = liveMonitor()->monitoredTrack();
    const bool wanted = track != trackedit::INVALID_TRACK
                        && trackInputs()->trackInput(track).kind == record::TrackInputKind::Microphone;
    if (!wanted) {
        if (m_running) {
            m_input->stop();
            deliverSungNotes(); // the last note's end
            m_deliverTimer.stop();
            m_running = false;
            m_device.clear();
        }
        return;
    }
    const std::string device = trackInputs()->resolvedDevice(trackInputs()->trackInput(track));
    if (m_running && device == m_device && m_input->isListening()) {
        return;
    }
    m_running = true; // also when it failed: a device change tries again
    m_device = device;
    m_input->start(device);
    m_deliverTimer.start();
}
