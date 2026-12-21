/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "midilivemonitor.h"

#include "framework/global/log.h"

#include <QTimer>

#include "au3-note-track/LiveEffectChain.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/NoteTrackSynth.h"
#include "au3-project/Project.h"
#include "au3-realtime-effects/RealtimeEffectList.h"
#include "au3-realtime-effects/RealtimeEffectState.h"

#include "au3wrap/internal/domaccessor.h"

using namespace au::miditrack;
using notetracksynth::LiveSynth;
using notetracksynth::LiveEffectChain;

void MidiLiveMonitor::init()
{
    if (midiInputDevices()) {
        midiInputDevices()->events().onReceive(this, [this](const MidiInputEvent& e) {
            if (m_track == trackedit::INVALID_TRACK && !m_preview) {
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

    // 20 times a second: cheap when there are no effects, and knob turns are heard within 50 ms
    m_effectsTimer = std::make_unique<QTimer>();
    m_effectsTimer->setInterval(50);
    QObject::connect(m_effectsTimer.get(), &QTimer::timeout, [this]() { syncEffects(); });
    m_effectsTimer->start();
}

void MidiLiveMonitor::syncEffects()
{
    LiveSynth& synth = LiveSynth::Get();
    const double rate = synth.StreamRate();

    std::vector<std::shared_ptr<RealtimeEffectState> > states;
    const auto project = globalContext() ? globalContext()->currentProject() : nullptr;
    if (rate > 0.0 && project && m_track != trackedit::INVALID_TRACK && !m_preview) {
        auto* au3Project = reinterpret_cast<AudacityProject*>(project->au3ProjectPtr());
        if (au3Project) {
            const auto addList = [&states](RealtimeEffectList& list) {
                if (!list.IsActive()) {
                    return;
                }
                for (size_t i = 0, n = list.GetStatesCount(); i < n; ++i) {
                    states.push_back(list.GetStateAt(i));
                }
            };
            if (auto* track = dynamic_cast<NoteTrack*>(au::au3::DomAccessor::findTrack(*au3Project, au::au3::Au3TrackId(m_track)))) {
                addList(RealtimeEffectList::Get(*track));
            }
            addList(RealtimeEffectList::Get(*au3Project)); // master effects, as in playback
        }
    }

    const auto current = synth.Effects();
    if (states.empty()) {
        if (current) {
            synth.SetEffects(nullptr);
        }
        return;
    }

    bool same = current && current->SampleRate() == rate && current->Sources().size() == states.size();
    for (size_t i = 0; same && i < states.size(); ++i) {
        same = current->Sources()[i].lock() == states[i];
    }
    if (same) {
        current->SyncSettings();
    } else {
        synth.SetEffects(LiveEffectChain::Build(states, rate));
    }
}

bool MidiLiveMonitor::setPreviewSound(const std::string& soundFontPath)
{
    LiveSynth& synth = LiveSynth::Get();
    synth.AllNotesOff();
    if (!soundFontPath.empty()) {
        m_preview = true;
        // Forget the track's sound, so update() reloads it after the preview
        const bool hadTrack = m_track != trackedit::INVALID_TRACK;
        m_track = trackedit::INVALID_TRACK;
        m_soundFont.clear();
        const bool ok = synth.SetSound(soundFontPath, 0, 0);
        if (hadTrack) {
            m_monitoredTrackChanged.notify();
        }
        return ok;
    }
    if (m_preview) {
        m_preview = false;
        synth.SetSound(std::string(), 0, 0);
        update();
    }
    return true;
}

void MidiLiveMonitor::deinit()
{
    if (m_effectsTimer) {
        m_effectsTimer->stop();
        m_effectsTimer.reset();
    }
    LiveSynth::Get().SetEffects(nullptr);
    m_preview = false;
    if (m_track != trackedit::INVALID_TRACK) {
        LiveSynth::Get().SetSound(std::string(), 0, 0);
        m_track = trackedit::INVALID_TRACK;
        m_monitoredTrackChanged.notify();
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
    const trackedit::TrackId before = m_track;
    updateSound();
    if (m_track != before) {
        m_monitoredTrackChanged.notify();
    }
}

void MidiLiveMonitor::updateSound()
{
    if (m_preview) {
        return;
    }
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
