/*
* Audacity: A Digital Audio Editor
*
* daw/main: MIDI tracks (phase C of .ai/notes/track-types.md).
*/
#include "miditrackmodule.h"

#include "framework/global/modularity/ioc.h"

#include "rcommand/icommandsregister.h"

#include "internal/midiinputdevices.h"
#include "internal/midilibrary.h"
#include "internal/miditrackcommandsregister.h"
#include "internal/miditrackcontroller.h"
#include "internal/au3miditracknotes.h"
#include "internal/midilivemonitor.h"
#include "internal/midirecorder.h"

#include "au3-note-track/NoteTrackSynth.h"

using namespace au::miditrack;
using namespace muse::modularity;

static const std::string mname("miditrack");

std::string MidiTrackModule::moduleName() const
{
    return mname;
}

void MidiTrackModule::registerExports()
{
    m_inputDevices = std::make_shared<MidiInputDevices>();

    globalIoc()->registerExport<IMidiInputDevices>(mname, m_inputDevices);

    m_library = std::make_shared<MidiLibrary>();
    globalIoc()->registerExport<IMidiLibrary>(mname, m_library);
}

void MidiTrackModule::resolveImports()
{
    auto cr = globalIoc()->resolve<muse::rcommand::ICommandsRegister>(mname);
    if (cr) {
        cr->reg(std::make_shared<MidiTrackCommandsRegister>());
    }
}

void MidiTrackModule::onInit(const muse::IApplication::RunMode& mode)
{
    if (mode != muse::IApplication::RunMode::GuiApp) {
        return;
    }
    m_inputDevices->init();
    m_library->init();
}

void MidiTrackModule::onDeinit()
{
    // Close the live-monitoring stream before PortAudio and the audio engine go away
    notetracksynth::LiveSynth::Get().Shutdown();
}

IContextSetup* MidiTrackModule::newContext(const ContextPtr& ctx) const
{
    return new MidiTrackContext(ctx);
}

void MidiTrackContext::registerExports()
{
    m_controller = std::make_shared<MidiTrackController>(iocContext());
    m_notes = std::make_shared<Au3MidiTrackNotes>(iocContext());
    m_liveMonitor = std::make_shared<MidiLiveMonitor>(iocContext());
    m_recorder = std::make_shared<MidiRecorder>(iocContext());

    ioc()->registerExport<IMidiTrackNotes>(mname, m_notes);
}

void MidiTrackContext::onInit(const muse::IApplication::RunMode& mode)
{
    if (mode == muse::IApplication::RunMode::AudioPluginRegistration) {
        return;
    }
    m_controller->init();
    m_notes->init();
    m_liveMonitor->init();
    m_recorder->init();
}

void MidiTrackContext::onDeinit()
{
    if (m_liveMonitor) {
        m_liveMonitor->deinit();
    }
}
