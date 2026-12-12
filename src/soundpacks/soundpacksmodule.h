/*
* Audacity: A Digital Audio Editor
*
* daw/main: optional sound packs (ADR-0022)
*/
#pragma once

#include <memory>

#include "modularity/imodulesetup.h"

namespace au::soundpacks {
class SoundPacksService;
class SoundPacksCommandsRegister;
class SoundPacksCommandsState;
class SoundPacksCommandsController;

class SoundPacksModule : public muse::modularity::IModuleSetup
{
public:
    std::string moduleName() const override;
    void registerExports() override;
    void resolveImports() override;
    void onDeinit() override;
    muse::modularity::IContextSetup* newContext(const muse::modularity::ContextPtr& ctx) const override;

private:
    std::shared_ptr<SoundPacksService> m_service;
    std::shared_ptr<SoundPacksCommandsRegister> m_commandsRegister;
};

//! The "Get sounds" command (project toolbar, next to Get effects)
class SoundPacksContext : public muse::modularity::IContextSetup
{
public:
    explicit SoundPacksContext(const muse::modularity::ContextPtr& ctx)
        : muse::modularity::IContextSetup(ctx) {}

    void resolveImports() override;
    void onInit(const muse::IApplication::RunMode& mode) override;
    void onDeinit() override;

private:
    std::shared_ptr<SoundPacksCommandsController> m_commandsController;
    std::shared_ptr<SoundPacksCommandsState> m_commandsState;
};
}
