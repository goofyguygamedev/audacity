/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "midilivemonitor.h"

#include "framework/global/log.h"

#include "au3-note-track/NoteTrackSynth.h"

using namespace au::miditrack;
using notetracksynth::LiveSynth;

void MidiLiveMonitor::init()
{
    if (midiInputDevices()) {
        midiInputDevices()->events().onReceive(this, [this](const MidiInputEvent& e) {
            if (m_track == trackedit::INVALID_TRACK) {
                return;
            }
            LiveSynth& synth = LiveSynth::Get();
            switch (e.type) {
            case MidiInputEvent::Type::NoteOn: synth.NoteOn(e.data1, e.data2);
                break;
            case MidiInputEvent::Type::NoteOff: synth.NoteOff(e.data1);
                break;
            case MidiInputEvent::Type::Control: synth.ControlChange(e.data1, e.data2);
                break;
            case MidiInputEvent::Type::PitchBend: synth.PitchBend(e.data1);
                break;
            }
        });
    }

    if (selectionController()) {
        selectionController()->selectedTracksChanged().onReceive(this, [this](const trackedit::TrackIdList&) { update(); });
    }
    if (trackNavigationController()) {
        trackNavigationController()->focusedTrackChanged().onReceive(this, [this](trackedit::TrackId, bool) { update(); });
    }
    if (midiTrackNotes()) {
        midiTrackNotes()->trackSoundChanged().onReceive(this, [this](trackedit::TrackId) { update(); });
    }
    if (midiLibrary()) {
        midiLibrary()->soundFontsChanged().onNotify(this, [this]() { update(); });
    }
    if (trackInputs()) {
        trackInputs()->trackInputChanged().onReceive(this, [this](trackedit::TrackId) { update(); }); // arming
    }
    if (globalContext()) {
        globalContext()->currentTrackeditProjectChanged().onNotify(this, [this]() {
            subscribeToProject();
            update();
        });
    }
    subscribeToProject();
    update();
}

void MidiLiveMonitor::deinit()
{
    if (m_track != trackedit::INVALID_TRACK) {
        LiveSynth::Get().SetSound(std::string(), 0, 0);
        m_track = trackedit::INVALID_TRACK;
    }
}

void MidiLiveMonitor::subscribeToProject()
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project) {
        return;
    }
    // A highlighted MIDI track can be deleted (or restored by undo)
    project->tracksChanged().onReceive(this, [this](const std::vector<trackedit::Track>&) { update(); },
                                       muse::async::Asyncable::Mode::SetReplace);
    project->trackRemoved().onReceive(this, [this](const trackedit::Track&) { update(); },
                                      muse::async::Asyncable::Mode::SetReplace);
}

void MidiLiveMonitor::update()
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    trackedit::TrackId track = trackedit::INVALID_TRACK;
    if (project && selectionController() && trackNavigationController()) {
        std::vector<trackedit::TrackId> armed;
        if (trackInputs()) {
            for (const trackedit::TrackId id : trackInputs()->armedNonAudioTracks()) {
                armed.push_back(id);
            }
        }
        track = chooseMonitoredTrack(trackNavigationController()->focusedTrack(), selectionController()->selectedTracks(),
                                     [&project](trackedit::TrackId id) {
            const auto t = project->track(id);
            return t && t->type == trackedit::TrackType::Midi;
        }, armed);
    }

    LiveSynth& synth = LiveSynth::Get();
    if (track == trackedit::INVALID_TRACK) {
        if (m_track != trackedit::INVALID_TRACK) {
            synth.AllNotesOff();
            synth.SetSound(std::string(), 0, 0);
        }
        m_track = trackedit::INVALID_TRACK;
        m_soundFont.clear();
        return;
    }

    const MidiTrackSoundInfo sound = midiTrackNotes() ? midiTrackNotes()->trackSound(track) : MidiTrackSoundInfo {};
    const std::string path = midiLibrary() ? midiLibrary()->resolveSoundFont(sound.soundFont) : std::string();

    if (track == m_track && path == m_soundFont && sound.bank == m_bank && sound.program == m_program) {
        return;
    }
    if (track != m_track) {
        synth.AllNotesOff();
    }

    if (path.empty() || !synth.SetSound(path, sound.bank, sound.program)) {
        LOGW() << "Live MIDI monitoring unavailable for track " << track << " (SoundFont: " << path << ")";
        m_track = trackedit::INVALID_TRACK;
        m_soundFont.clear();
        return;
    }
    m_track = track;
    m_soundFont = path;
    m_bank = sound.bank;
    m_program = sound.program;
}
