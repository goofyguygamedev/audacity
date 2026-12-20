/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI (ADR-0029)
*/
#pragma once

#include <memory>

#include "modularity/imodulesetup.h"

namespace au::songtomidi {
class AudioToMidi;
class SongToMidiCommandsRegister;
class SongToMidiCommandsState;
class SongToMidiCommandsController;

class SongToMidiModule : public muse::modularity::IModuleSetup
{
public:
    std::string moduleName() const override;
    void resolveImports() override;
    void onDeinit() override;
    muse::modularity::IContextSetup* newContext(const muse::modularity::ContextPtr& ctx) const override;

private:
    std::shared_ptr<SongToMidiCommandsRegister> m_commandsRegister;
};

//! The converter and its command, per project window
class SongToMidiContext : public muse::modularity::IContextSetup
{
public:
    explicit SongToMidiContext(const muse::modularity::ContextPtr& ctx)
        : muse::modularity::IContextSetup(ctx) {}

    void registerExports() override;
    void resolveImports() override;
    void onInit(const muse::IApplication::RunMode& mode) override;
    void onDeinit() override;

private:
    std::shared_ptr<AudioToMidi> m_converter;
    std::shared_ptr<SongToMidiCommandsController> m_commandsController;
    std::shared_ptr<SongToMidiCommandsState> m_commandsState;
};
}
