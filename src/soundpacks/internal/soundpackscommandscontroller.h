/*
* Audacity: A Digital Audio Editor
*
* daw/main: the "Get sounds" command (opens the Sound packs window), its state and its handler
*/
#pragma once

#include "framework/global/modularity/ioc.h"
#include "framework/interactive/iinteractive.h"
#include "framework/rcommand/commandable.h"
#include "framework/rcommand/icommanddispatcher.h"
#include "framework/rcommand/imodulecommandsregister.h"
#include "framework/rcommand/imodulecommandsstate.h"

namespace au::soundpacks {
class SoundPacksCommandsRegister : public muse::rcommand::IModuleCommandsRegister
{
public:
    std::string moduleName() const override;
    const std::vector<muse::rcommand::Command>& commandList() const override;
    const std::vector<muse::rcommand::CommandInfo>& commandInfoList() const override;
};

//! Always available (the window works without a project too)
class SoundPacksCommandsState : public muse::rcommand::IModuleCommandsState
{
public:
    std::string moduleName() const override;
    void init() override {}
    void deinit() override {}
    muse::rcommand::CommandState commandState(const muse::rcommand::Command& command) const override;
    muse::async::Channel<muse::rcommand::Command, muse::rcommand::CommandState> commandStateChanged() const override;
};

class SoundPacksCommandsController : public muse::rcommand::Commandable, public muse::Contextable
{
    muse::ContextInject<muse::rcommand::ICommandDispatcher> commandDispatcher { this };
    muse::ContextInject<muse::IInteractive> interactive { this };

public:
    explicit SoundPacksCommandsController(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    void init();
    void deinit();
};
}
