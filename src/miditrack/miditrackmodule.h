/*
* Audacity: A Digital Audio Editor
*
* daw/main: MIDI tracks (phase C of .ai/notes/track-types.md).
*/
#pragma once

#include <memory>

#include "modularity/imodulesetup.h"

namespace au::miditrack {
class MidiInputDevices;
class MidiLibrary;
class MidiTrackController;
class Au3MidiTrackNotes;
class MidiLiveMonitor;
class MidiRecorder;
class Au3SampleInstruments;
class PatternActions;

class MidiTrackModule : public muse::modularity::IModuleSetup
{
public:
    std::string moduleName() const override;

    void registerExports() override;
    void resolveImports() override;
    void onInit(const muse::IApplication::RunMode& mode) override;
    void onDeinit() override;

    muse::modularity::IContextSetup* newContext(const muse::modularity::ContextPtr& ctx) const override;

private:
    std::shared_ptr<MidiInputDevices> m_inputDevices;
    std::shared_ptr<MidiLibrary> m_library;
};

class MidiTrackContext : public muse::modularity::IContextSetup
{
public:
    MidiTrackContext(const muse::modularity::ContextPtr& ctx)
        : muse::modularity::IContextSetup(ctx) {}

    void registerExports() override;
    void resolveImports() override;
    void onInit(const muse::IApplication::RunMode& mode) override;
    void onDeinit() override;

private:
    std::shared_ptr<MidiTrackController> m_controller;
    std::shared_ptr<Au3MidiTrackNotes> m_notes;
    std::shared_ptr<MidiLiveMonitor> m_liveMonitor;
    std::shared_ptr<MidiRecorder> m_recorder;
    std::shared_ptr<Au3SampleInstruments> m_sampleInstruments;
    std::shared_ptr<PatternActions> m_patternActions;
};
}
