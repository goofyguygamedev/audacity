/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030)
*/
#include "voicemidimodule.h"

#include "framework/global/modularity/ioc.h"
#include "framework/rcommand/icommandsregister.h"
#include "framework/rcommand/icommandsstate.h"

#include "internal/voiceinput.h"
#include "internal/voicemidicontroller.h"
#include "internal/voicemidicommandscontroller.h"

using namespace au::voicemidi;
using namespace muse::modularity;

static const std::string mname("voicemidi");

std::string VoiceMidiModule::moduleName() const
{
    return mname;
}

void VoiceMidiModule::registerExports()
{
    m_input = std::make_shared<VoiceInput>();
    globalIoc()->registerExport<IVoiceMidi>(mname, m_input);
}

void VoiceMidiModule::resolveImports()
{
    if (auto cr = globalIoc()->resolve<muse::rcommand::ICommandsRegister>(mname)) {
        m_commandsRegister = std::make_shared<VoiceMidiCommandsRegister>();
        cr->reg(m_commandsRegister);
    }
}

void VoiceMidiModule::onInit(const muse::IApplication::RunMode&)
{
    m_input->init();
}

void VoiceMidiModule::onDeinit()
{
    if (m_input) {
        m_input->stop(); // before the live synth closes
    }
    if (m_commandsRegister) {
        if (auto cr = globalIoc()->resolve<muse::rcommand::ICommandsRegister>(mname)) {
            cr->unreg(m_commandsRegister);
        }
        m_commandsRegister.reset();
    }
}

IContextSetup* VoiceMidiModule::newContext(const ContextPtr& ctx) const
{
    return new VoiceMidiContext(ctx, m_input);
}

void VoiceMidiContext::resolveImports()
{
    // Every module that registers commands needs a state provider, or they stay greyed out
    if (auto cs = ioc()->resolve<muse::rcommand::ICommandsState>(mname)) {
        m_commandsState = std::make_shared<VoiceMidiCommandsState>(iocContext());
        cs->reg(m_commandsState);
    }
}

void VoiceMidiContext::onInit(const muse::IApplication::RunMode& mode)
{
    if (mode != muse::IApplication::RunMode::GuiApp) {
        return;
    }
    m_controller = std::make_shared<VoiceMidiController>(iocContext(), m_input);
    m_controller->init();
    m_commandsController = std::make_shared<VoiceMidiCommandsController>(iocContext());
    m_commandsController->init();
}

void VoiceMidiContext::onDeinit()
{
    if (m_controller) {
        m_controller->deinit();
        m_controller.reset();
    }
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
