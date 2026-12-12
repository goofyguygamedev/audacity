/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator (ADR-0023)
*/
#pragma once

#include <memory>

#include "modularity/imodulesetup.h"

namespace au::songgen {
class SongGenerator;
class SongGenCommandsRegister;
class SongGenCommandsState;
class SongGenCommandsController;

class SongGenModule : public muse::modularity::IModuleSetup
{
public:
    std::string moduleName() const override;
    void resolveImports() override;
    void onDeinit() override;
    muse::modularity::IContextSetup* newContext(const muse::modularity::ContextPtr& ctx) const override;

private:
    std::shared_ptr<SongGenCommandsRegister> m_commandsRegister;
};

//! The generator and its commands, per project window
class SongGenContext : public muse::modularity::IContextSetup
{
public:
    explicit SongGenContext(const muse::modularity::ContextPtr& ctx)
        : muse::modularity::IContextSetup(ctx) {}

    void registerExports() override;
    void resolveImports() override;
    void onInit(const muse::IApplication::RunMode& mode) override;
    void onDeinit() override;

private:
    std::shared_ptr<SongGenerator> m_generator;
    std::shared_ptr<SongGenCommandsController> m_commandsController;
    std::shared_ptr<SongGenCommandsState> m_commandsState;
};
}
