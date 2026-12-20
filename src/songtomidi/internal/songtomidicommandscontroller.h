/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI command: the register, its enabled state (a project is open) and the handler
*/
#pragma once

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/interactive/iinteractive.h"
#include "framework/rcommand/commandable.h"
#include "framework/rcommand/icommanddispatcher.h"
#include "framework/rcommand/imodulecommandsregister.h"
#include "framework/rcommand/imodulecommandsstate.h"

#include "context/iglobalcontext.h"

namespace au::songtomidi {
class SongToMidiCommandsRegister : public muse::rcommand::IModuleCommandsRegister
{
public:
    std::string moduleName() const override;
    const std::vector<muse::rcommand::Command>& commandList() const override;
    const std::vector<muse::rcommand::CommandInfo>& commandInfoList() const override;
};

class SongToMidiCommandsState : public muse::rcommand::IModuleCommandsState, public muse::Contextable, public muse::async::Asyncable
{
    muse::ContextInject<au::context::IGlobalContext> globalContext{ this };

public:
    explicit SongToMidiCommandsState(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    std::string moduleName() const override;
    void init() override;
    void deinit() override;
    muse::rcommand::CommandState commandState(const muse::rcommand::Command& command) const override;
    muse::async::Channel<muse::rcommand::Command, muse::rcommand::CommandState> commandStateChanged() const override;

private:
    muse::async::Channel<muse::rcommand::Command, muse::rcommand::CommandState> m_stateChanged;
};

class SongToMidiCommandsController : public muse::rcommand::Commandable, public muse::Contextable
{
    muse::ContextInject<muse::rcommand::ICommandDispatcher> commandDispatcher { this };
    muse::ContextInject<muse::IInteractive> interactive { this };

public:
    explicit SongToMidiCommandsController(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    void init();
    void deinit();

private:
    muse::Ret openDialog(const muse::rcommand::Params& params);
};
}
