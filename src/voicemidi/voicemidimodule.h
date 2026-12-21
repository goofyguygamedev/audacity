/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030)
*/
#pragma once

#include <memory>

#include "modularity/imodulesetup.h"

namespace au::voicemidi {
class VoiceInput;
class VoiceMidiController;
class VoiceMidiCommandsRegister;
class VoiceMidiCommandsState;
class VoiceMidiCommandsController;

class VoiceMidiModule : public muse::modularity::IModuleSetup
{
public:
    std::string moduleName() const override;
    void registerExports() override;
    void resolveImports() override;
    void onInit(const muse::IApplication::RunMode& mode) override;
    void onDeinit() override;
    muse::modularity::IContextSetup* newContext(const muse::modularity::ContextPtr& ctx) const override;

private:
    std::shared_ptr<VoiceInput> m_input; // one microphone for the app
    std::shared_ptr<VoiceMidiCommandsRegister> m_commandsRegister;
};

//! Per project window: follows its highlighted MIDI track
class VoiceMidiContext : public muse::modularity::IContextSetup
{
public:
    VoiceMidiContext(const muse::modularity::ContextPtr& ctx, std::shared_ptr<VoiceInput> input)
        : muse::modularity::IContextSetup(ctx), m_input(std::move(input)) {}

    void resolveImports() override;
    void onInit(const muse::IApplication::RunMode& mode) override;
    void onDeinit() override;

private:
    std::shared_ptr<VoiceInput> m_input;
    std::shared_ptr<VoiceMidiController> m_controller;
    std::shared_ptr<VoiceMidiCommandsState> m_commandsState;
    std::shared_ptr<VoiceMidiCommandsController> m_commandsController;
};
}
