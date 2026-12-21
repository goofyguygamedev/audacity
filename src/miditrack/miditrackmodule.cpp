/*
* Audacity: A Digital Audio Editor
*
* daw/main: MIDI tracks (phase C of .ai/notes/track-types.md).
*/
#include "miditrackmodule.h"

#include "framework/global/modularity/ioc.h"

#include "rcommand/icommandsregister.h"
#include "rcommand/icommandsstate.h"

#include "internal/midiinputdevices.h"
#include "internal/midilibrary.h"
#include "internal/miditrackcommandsregister.h"
#include "internal/miditrackcommandsstate.h"
#include "internal/miditrackcontroller.h"
#include "internal/au3miditracknotes.h"
#include "internal/midilivemonitor.h"
#include "internal/midirecorder.h"
#include "internal/sampler/au3sampleinstruments.h"
#include "internal/gameexport/gamemusicexportplugin.h"
#include "internal/gameexport/vorbisencoder.h"
#include "internal/patternactions.h"

#include "au3-note-track/NoteTrackSynth.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/MidiTrackSound.h"
#include "au3-import-export/ExportPluginHelpers.h"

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

    // The "MIDI + SoundFont, for game engines" export format. Registered before any module's
    // onInit, because Au3WrapModule::onInit builds the export format list.
    gameexport::GameMusicExportPlugin::Register();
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

    // Export renders MIDI tracks through their synth, like playback does
    std::weak_ptr<MidiLibrary> library = m_library;
    ExportPluginHelpers::SetOtherTrackSequenceFactory([library](const PlayableTrack& track, double rate)
                                                      -> std::shared_ptr<const WideSampleSequence> {
        const auto* noteTrack = dynamic_cast<const NoteTrack*>(&track);
        const auto lib = library.lock();
        if (!noteTrack || !lib) {
            return {};
        }
        const std::string soundFont = lib->resolveSoundFont(MidiTrackSound::Get(*noteTrack).soundFont);
        // Silence rather than nothing if the SoundFont is missing, so the export's channel count holds
        return NoteTrackSynthSequence::Create(*noteTrack, soundFont, rate, true);
    });

    gameexport::GameMusicEnvironment env;
    env.resolveSoundFont = [library](const std::string& stored) {
        const auto lib = library.lock();
        return lib ? lib->resolveSoundFont(stored) : std::string();
    };
    env.vorbisDecoder = notetracksynth::DecodeVorbis;
    env.vorbisEncoder = [](const int16_t* pcm, size_t count, uint32_t rate, std::vector<uint8_t>& out) {
        return gameexport::encodeVorbis(pcm, count, rate, out);
    };
    gameexport::GameMusicExportPlugin::SetEnvironment(std::move(env));
}

void MidiTrackModule::onDeinit()
{
    // Close the live-monitoring stream before PortAudio and the audio engine go away
    notetracksynth::LiveSynth::Get().Shutdown();
    ExportPluginHelpers::SetOtherTrackSequenceFactory({});
    gameexport::GameMusicExportPlugin::SetEnvironment({});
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
    m_sampleInstruments = std::make_shared<Au3SampleInstruments>(iocContext(), m_liveMonitor);

    ioc()->registerExport<IMidiTrackNotes>(mname, m_notes);
    ioc()->registerExport<IMidiLiveMonitor>(mname, m_liveMonitor); // daw/main: ADR-0030
    ioc()->registerExport<IMidiRecorder>(mname, m_recorder); // daw/main: voice takes (ADR-0030)
    ioc()->registerExport<ISampleInstruments>(mname, m_sampleInstruments);
    m_patternActions = std::make_shared<PatternActions>(iocContext());
    ioc()->registerExport<IPatternActions>(mname, m_patternActions);
}

void MidiTrackContext::resolveImports()
{
    // daw/main: without this, every miditrack command shows as disabled in menus
    auto cs = ioc()->resolve<muse::rcommand::ICommandsState>(mname);
    if (cs) {
        cs->reg(std::make_shared<MidiTrackCommandsState>(iocContext()));
    }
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
    if (m_patternActions) {
        m_patternActions->stopPreview();
    }
    if (m_sampleInstruments) {
        m_sampleInstruments->stopPreview();
    }
    if (m_liveMonitor) {
        m_liveMonitor->deinit();
    }
}
