/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song commands: the register, their enabled state (a project is open) and handlers
*/
#pragma once

#include <map>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/interactive/iinteractive.h"
#include "framework/rcommand/commandable.h"
#include "framework/rcommand/icommanddispatcher.h"
#include "framework/rcommand/icommandsregister.h"
#include "framework/rcommand/imodulecommandsregister.h"
#include "framework/rcommand/imodulecommandsstate.h"

#include "context/iglobalcontext.h"

#include "../isonggenerator.h"

namespace au::songgen {
class SongGenCommandsRegister : public muse::rcommand::IModuleCommandsRegister
{
public:
    std::string moduleName() const override;
    const std::vector<muse::rcommand::Command>& commandList() const override;
    const std::vector<muse::rcommand::CommandInfo>& commandInfoList() const override;
};

class SongGenCommandsState : public muse::rcommand::IModuleCommandsState, public muse::Contextable, public muse::async::Asyncable
{
    muse::ContextInject<au::context::IGlobalContext> globalContext{ this };

public:
    explicit SongGenCommandsState(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    std::string moduleName() const override;
    void init() override;
    void deinit() override;
    muse::rcommand::CommandState commandState(const muse::rcommand::Command& command) const override;
    muse::async::Channel<muse::rcommand::Command, muse::rcommand::CommandState> commandStateChanged() const override;

private:
    void update();

    std::map<muse::rcommand::Command, muse::rcommand::CommandState> m_states;
    muse::async::Channel<muse::rcommand::Command, muse::rcommand::CommandState> m_stateChanged;
};

class SongGenCommandsController : public muse::rcommand::Commandable, public muse::Contextable
{
    muse::ContextInject<muse::rcommand::ICommandDispatcher> commandDispatcher { this };
    muse::ContextInject<muse::IInteractive> interactive { this };
    muse::ContextInject<ISongGenerator> songGenerator { this };

public:
    explicit SongGenCommandsController(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    void init();
    void deinit();
};
}
