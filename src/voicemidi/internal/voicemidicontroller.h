/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030): opens the microphone while the highlighted MIDI track
* listens to the voice (its input is a Microphone input), and closes it otherwise.
*/
#pragma once

#include <memory>
#include <string>
#include <vector>

#include <QTimer>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "context/iglobalcontext.h"
#include "miditrack/imidilivemonitor.h"
#include "miditrack/imiditracknotes.h"
#include "miditrack/imidirecorder.h"
#include "playback/itrackplaybackcontrol.h"
#include "record/irecordtrackinputs.h"

#include "voiceinput.h"

namespace au::voicemidi {

class VoiceMidiController : public muse::async::Asyncable, public muse::Contextable
{
    muse::ContextInject<miditrack::IMidiLiveMonitor> liveMonitor{ this };
    muse::ContextInject<record::IRecordTrackInputs> trackInputs{ this };
    muse::ContextInject<miditrack::IMidiTrackNotes> midiTrackNotes{ this };
    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<miditrack::IMidiRecorder> midiRecorder{ this };
    muse::ContextInject<playback::ITrackPlaybackControl> trackPlaybackControl{ this };

public:
    VoiceMidiController(const muse::modularity::ContextPtr& ctx, std::shared_ptr<VoiceInput> input)
        : muse::Contextable(ctx), m_input(std::move(input)) {}

    void init();
    void deinit();

private:
    void update();
    //! Key correction follows the highlighted track's key (its own, else the project's)
    void updateSongKey();
    void subscribeToProject();
    //! Muted, or another track soloed: the voice plays no sound (it is still followed and recorded)
    void updateSilenced();
    //! The notes sung since the last call go to the recorder (dropped when nothing records)
    void deliverSungNotes();

    std::shared_ptr<VoiceInput> m_input;
    bool m_running = false;
    std::string m_device;
    QTimer m_deliverTimer;
    std::vector<SungNote> m_sung;
};
}
