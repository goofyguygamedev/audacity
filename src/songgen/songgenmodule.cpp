/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator (ADR-0023)
*/
#include "songgenmodule.h"

#include "framework/global/modularity/ioc.h"

#include "framework/rcommand/icommandsregister.h"
#include "framework/rcommand/icommandsstate.h"

#include "internal/songgencommandscontroller.h"
#include "internal/songgenerator.h"

using namespace au::songgen;
using namespace muse::modularity;

static const std::string mname("songgen");

std::string SongGenModule::moduleName() const
{
    return mname;
}

void SongGenModule::resolveImports()
{
    auto cr = globalIoc()->resolve<muse::rcommand::ICommandsRegister>(mname);
    if (cr) {
        m_commandsRegister = std::make_shared<SongGenCommandsRegister>();
        cr->reg(m_commandsRegister);
    }
}

IContextSetup* SongGenModule::newContext(const ContextPtr& ctx) const
{
    return new SongGenContext(ctx);
}

void SongGenModule::onDeinit()
{
    if (m_commandsRegister) {
        if (auto cr = globalIoc()->resolve<muse::rcommand::ICommandsRegister>(mname)) {
            cr->unreg(m_commandsRegister);
        }
        m_commandsRegister.reset();
    }
}

void SongGenContext::registerExports()
{
    m_generator = std::make_shared<SongGenerator>(iocContext());
    ioc()->registerExport<ISongGenerator>(mname, m_generator);
}

void SongGenContext::resolveImports()
{
    auto cs = ioc()->resolve<muse::rcommand::ICommandsState>(mname);
    if (cs) {
        m_commandsState = std::make_shared<SongGenCommandsState>(iocContext());
        cs->reg(m_commandsState);
    }
}

void SongGenContext::onInit(const muse::IApplication::RunMode& mode)
{
    if (mode != muse::IApplication::RunMode::GuiApp) {
        return;
    }
    m_commandsController = std::make_shared<SongGenCommandsController>(iocContext());
    m_commandsController->init();
}

void SongGenContext::onDeinit()
{
    if (m_commandsController) {
        m_commandsController->deinit();
        m_commandsController.reset();
    }
    if (m_commandsState) {
        if (auto cs = ioc()->resolve<muse::rcommand::ICommandsState>(mname)) {
            cs->unreg(m_commandsState);
        }
        m_commandsState.reset();
    }
    m_generator.reset();
}
