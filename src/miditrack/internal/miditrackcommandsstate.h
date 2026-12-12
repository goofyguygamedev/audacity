/*
* Audacity: A Digital Audio Editor
*
* daw/main: enabled state of the miditrack commands. Without a provider for the module, muse's
* CommandsState reports every miditrack command as disabled (greyed out in menus).
*/
#pragma once

#include <map>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/rcommand/icommandsregister.h"
#include "framework/rcommand/imodulecommandsstate.h"

#include "context/iglobalcontext.h"

namespace au::miditrack {
class MidiTrackCommandsState : public muse::rcommand::IModuleCommandsState, public muse::Contextable,
    public muse::async::Asyncable
{
    muse::GlobalInject<muse::rcommand::ICommandsRegister> commandsRegister;
    muse::ContextInject<au::context::IGlobalContext> globalContext{ this };

public:
    MidiTrackCommandsState(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    std::string moduleName() const override;

    void init() override;
    void deinit() override;

    muse::rcommand::CommandState commandState(const muse::rcommand::Command& command) const override;
    muse::async::Channel<muse::rcommand::Command, muse::rcommand::CommandState> commandStateChanged() const override;

private:
    void updateCommandStates();

    muse::rcommand::IModuleCommandsRegisterPtr m_moduleRegister;
    std::map<muse::rcommand::Command, muse::rcommand::CommandState> m_commandStates;
    muse::async::Channel<muse::rcommand::Command, muse::rcommand::CommandState> m_commandStateChanged;
};
}
