/*
* Audacity: A Digital Audio Editor
*
* daw/main: optional sound packs (ADR-0022)
*/
#include "soundpacksmodule.h"

#include "framework/global/modularity/ioc.h"

#include "framework/rcommand/icommandsregister.h"
#include "framework/rcommand/icommandsstate.h"

#include "internal/soundpackscommandscontroller.h"
#include "internal/soundpacksservice.h"

using namespace au::soundpacks;
using namespace muse::modularity;

static const std::string mname("soundpacks");

std::string SoundPacksModule::moduleName() const
{
    return mname;
}

void SoundPacksModule::registerExports()
{
    m_service = std::make_shared<SoundPacksService>();
    globalIoc()->registerExport<ISoundPacks>(mname, m_service);
}

void SoundPacksModule::resolveImports()
{
    auto cr = globalIoc()->resolve<muse::rcommand::ICommandsRegister>(mname);
    if (cr) {
        m_commandsRegister = std::make_shared<SoundPacksCommandsRegister>();
        cr->reg(m_commandsRegister);
    }
}

IContextSetup* SoundPacksModule::newContext(const ContextPtr& ctx) const
{
    return new SoundPacksContext(ctx);
}

void SoundPacksModule::onDeinit()
{
    if (m_commandsRegister) {
        if (auto cr = globalIoc()->resolve<muse::rcommand::ICommandsRegister>(mname)) {
            cr->unreg(m_commandsRegister);
        }
        m_commandsRegister.reset();
    }
    if (m_service) {
        m_service->cancelAll(); // a half-done download leaves only its .part file, which is removed
    }
}

void SoundPacksContext::resolveImports()
{
    auto cs = ioc()->resolve<muse::rcommand::ICommandsState>(mname);
    if (cs) {
        m_commandsState = std::make_shared<SoundPacksCommandsState>();
        cs->reg(m_commandsState);
    }
}

void SoundPacksContext::onInit(const muse::IApplication::RunMode& mode)
{
    if (mode != muse::IApplication::RunMode::GuiApp) {
        return;
    }
    m_commandsController = std::make_shared<SoundPacksCommandsController>(iocContext());
    m_commandsController->init();
}

void SoundPacksContext::onDeinit()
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
}
