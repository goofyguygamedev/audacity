/*
* Audacity: A Digital Audio Editor
*
* daw/main: records the MIDI keyboard into armed MIDI tracks.
* - During a normal (audio) recording, armed MIDI tracks record along.
* - With only MIDI tracks armed, Record starts a MIDI take instead (RecordController dispatches
*   MIDITRACK_RECORD_TAKE_COMMAND): the song plays from the cursor and the keyboard is recorded
*   until Record or Stop is pressed.
* Notes are timestamped with the audio stream time, i.e. against what is being heard.
*/
#pragma once

#include <map>
#include <vector>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/rcommand/commandable.h"
#include "framework/rcommand/icommanddispatcher.h"

#include "context/iglobalcontext.h"
#include "playback/iplayback.h"
#include "record/irecordcontroller.h"
#include "record/irecordtrackinputs.h"

#include "../imidiinputdevices.h"
#include "../imidirecorder.h"
#include "../imiditracknotes.h"

namespace au::miditrack {
class MidiRecorder : public IMidiRecorder, public muse::rcommand::Commandable, public muse::async::Asyncable, public muse::Contextable
{
    muse::GlobalInject<IMidiInputDevices> midiInputDevices;

    muse::ContextInject<muse::rcommand::ICommandDispatcher> commandDispatcher{ this };
    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<playback::IPlayback> playback{ this };
    muse::ContextInject<record::IRecordController> recordController{ this };
    muse::ContextInject<record::IRecordTrackInputs> trackInputs{ this };
    muse::ContextInject<IMidiTrackNotes> midiTrackNotes{ this };

public:
    MidiRecorder(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    void init();

    bool isRecording() const override { return m_active; }
    void addVoiceNote(int pitch, int velocity, double secondsAgo) override;

private:
    muse::Ret toggleMidiTake();
    void begin(bool midiOnly);
    void finish();
    void onEvent(const MidiInputEvent& e);
    double now() const;
    std::vector<trackedit::TrackId> armedMidiTracks() const;

    bool m_active = false;
    bool m_midiOnly = false;
    double m_takeStart = 0.0;
    std::vector<trackedit::TrackId> m_tracks;
    std::map<int, MidiNote> m_held; //!< pitch -> note waiting for its note-off
    MidiNotes m_recorded;
    // The voice (ADR-0030): its own notes, for the armed tracks whose input is the voice
    std::map<int, MidiNote> m_voiceHeld;
    MidiNotes m_voiceRecorded;
};
}
