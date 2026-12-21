/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "midirecorder.h"

#include <algorithm>
#include <cmath>

#include "framework/global/log.h"

#include "au3-audio-io/AudioIO.h"

#include "../miditrackcommands.h"

using namespace au::miditrack;

namespace {
//! How long a MIDI-only take may run when nobody stops it
constexpr double MAX_TAKE_SECONDS = 2 * 60 * 60;
constexpr double MIN_NOTE_SECONDS = 0.02;
}

void MidiRecorder::init()
{
    commandDispatcher()->onRequest(this, MIDITRACK_RECORD_TAKE_COMMAND, [this]() { return toggleMidiTake(); });

    if (recordController()) {
        recordController()->isRecordingChanged().onNotify(this, [this]() {
            const bool recording = recordController()->isRecording();
            if (recording && !m_active) {
                begin(false); // audio recording: armed MIDI tracks record along
            } else if (!recording && m_active && !m_midiOnly) {
                finish();
            }
        });
    }

    if (playback() && playback()->player()) {
        playback()->player()->playbackStatusChanged().onReceive(this, [this](playback::PlaybackStatus status) {
            if (m_active && m_midiOnly && status == playback::PlaybackStatus::Stopped) {
                finish();
            }
        });
    }

    if (midiInputDevices()) {
        midiInputDevices()->events().onReceive(this, [this](const MidiInputEvent& e) { onEvent(e); });
    }
}

std::vector<au::trackedit::TrackId> MidiRecorder::armedMidiTracks() const
{
    std::vector<trackedit::TrackId> result;
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project || !trackInputs()) {
        return result;
    }
    for (const trackedit::Track& t : project->trackList()) {
        if (t.type == trackedit::TrackType::Midi && trackInputs()->isArmed(t.id)) {
            result.push_back(t.id);
        }
    }
    return result;
}

double MidiRecorder::now() const
{
    // The time of what is being heard; the player's position is a less precise fallback
    if (AudioIO* audioIO = AudioIO::Get()) {
        const double t = audioIO->GetTransportTime();
        if (std::isfinite(t) && t >= 0.0 && audioIO->IsStreamActive()) {
            return t;
        }
    }
    return playback() && playback()->player() ? playback()->player()->playbackPosition().raw() : 0.0;
}

muse::Ret MidiRecorder::toggleMidiTake()
{
    if (m_active) {
        if (m_midiOnly && playback() && playback()->player()) {
            playback()->player()->stop(); // finish() follows on the Stopped status
        }
        return muse::make_ok();
    }
    begin(true);
    return muse::make_ok();
}

void MidiRecorder::begin(bool midiOnly)
{
    m_tracks = armedMidiTracks();
    if (m_tracks.empty()) {
        return;
    }
    m_held.clear();
    m_recorded.clear();
    m_voiceHeld.clear();
    m_voiceRecorded.clear();
    m_midiOnly = midiOnly;

    if (midiOnly) {
        auto player = playback() ? playback()->player() : nullptr;
        if (!player) {
            return;
        }
        const double start = player->playbackPosition().raw();
        m_takeStart = start;
        m_active = true;
        player->playRange(playback::PlaybackRegion { muse::secs_t(start), muse::secs_t(start + MAX_TAKE_SECONDS) });
    } else {
        m_takeStart = now();
        m_active = true;
    }
    LOGI() << "MIDI recording started at " << m_takeStart << (midiOnly ? " (MIDI take)" : " (with audio)");
}

void MidiRecorder::onEvent(const MidiInputEvent& e)
{
    if (!m_active) {
        return;
    }
    const double t = now();
    switch (e.type) {
    case MidiInputEvent::Type::NoteOn: {
        // A repeated note-on closes the previous one
        if (auto it = m_held.find(e.data1); it != m_held.end()) {
            it->second.duration = std::max(MIN_NOTE_SECONDS, t - it->second.startTime);
            m_recorded.push_back(it->second);
            m_held.erase(it);
        }
        MidiNote n;
        n.startTime = t;
        n.pitch = e.data1;
        n.velocity = e.data2;
        m_held[e.data1] = n;
        break;
    }
    case MidiInputEvent::Type::NoteOff:
        if (auto it = m_held.find(e.data1); it != m_held.end()) {
            it->second.duration = std::max(MIN_NOTE_SECONDS, t - it->second.startTime);
            m_recorded.push_back(it->second);
            m_held.erase(it);
        }
        break;
    default:
        break; // controllers and pitch bend are heard live but not recorded yet
    }
}

void MidiRecorder::addVoiceNote(int pitch, int velocity, double secondsAgo)
{
    if (!m_active) {
        return;
    }
    // Sung before the take started (the voice is recognised a little late): starts with the take
    const double t = std::max(m_takeStart, now() - std::max(0.0, secondsAgo));
    const auto close = [this, t](int p) {
        if (auto it = m_voiceHeld.find(p); it != m_voiceHeld.end()) {
            it->second.duration = std::max(MIN_NOTE_SECONDS, t - it->second.startTime);
            m_voiceRecorded.push_back(it->second);
            m_voiceHeld.erase(it);
        }
    };
    close(pitch);
    if (velocity > 0) {
        MidiNote n;
        n.startTime = t;
        n.pitch = pitch;
        n.velocity = velocity;
        m_voiceHeld[pitch] = n;
    }
}

void MidiRecorder::finish()
{
    if (!m_active) {
        return;
    }
    m_active = false;
    const double end = std::max(m_takeStart, now());
    for (auto& [pitch, n] : m_held) {
        n.duration = std::max(MIN_NOTE_SECONDS, end - n.startTime);
        m_recorded.push_back(n);
    }
    m_held.clear();
    for (auto& [pitch, n] : m_voiceHeld) {
        n.duration = std::max(MIN_NOTE_SECONDS, end - n.startTime);
        m_voiceRecorded.push_back(n);
    }
    m_voiceHeld.clear();

    // The stream time after stopping can be stale: take the end from the notes if it is later
    double takeEnd = end;
    for (const MidiNotes* notes : { &m_recorded, &m_voiceRecorded }) {
        for (const MidiNote& n : *notes) {
            takeEnd = std::max(takeEnd, n.startTime + n.duration);
        }
    }

    LOGI() << "MIDI recording finished: " << m_recorded.size() << " notes, " << m_voiceRecorded.size() << " sung";
    if (midiTrackNotes()) {
        for (const trackedit::TrackId track : m_tracks) {
            // The keyboard records into every armed MIDI track, the voice into those listening to it
            MidiNotes notes = m_recorded;
            if (trackInputs() && trackInputs()->trackInput(track).kind == record::TrackInputKind::Microphone) {
                notes.insert(notes.end(), m_voiceRecorded.begin(), m_voiceRecorded.end());
            }
            if (!notes.empty()) {
                std::sort(notes.begin(), notes.end(), [](const MidiNote& a, const MidiNote& b) { return a.startTime < b.startTime; });
                midiTrackNotes()->addRecordedNotes(track, notes, m_takeStart, takeEnd);
            }
        }
    }
    m_recorded.clear();
    m_voiceRecorded.clear();
}
