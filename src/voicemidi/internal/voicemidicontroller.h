/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030): opens the microphone while the highlighted MIDI track
* listens to the voice (its input is a Microphone input), and closes it otherwise.
*/
#pragma once

#include <memory>
#include <string>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "miditrack/imidilivemonitor.h"
#include "record/irecordtrackinputs.h"

namespace au::voicemidi {
class VoiceInput;

class VoiceMidiController : public muse::async::Asyncable, public muse::Contextable
{
    muse::ContextInject<miditrack::IMidiLiveMonitor> liveMonitor{ this };
    muse::ContextInject<record::IRecordTrackInputs> trackInputs{ this };

public:
    VoiceMidiController(const muse::modularity::ContextPtr& ctx, std::shared_ptr<VoiceInput> input)
        : muse::Contextable(ctx), m_input(std::move(input)) {}

    void init();
    void deinit();

private:
    void update();

    std::shared_ptr<VoiceInput> m_input;
    bool m_running = false;
    std::string m_device;
};
}
