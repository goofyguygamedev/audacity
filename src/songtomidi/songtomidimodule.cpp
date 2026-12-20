/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI (ADR-0029)
*/
#include "songtomidimodule.h"

#include "framework/global/modularity/ioc.h"

#include "framework/rcommand/icommandsregister.h"
#include "framework/rcommand/icommandsstate.h"

#include "internal/songtomidicommandscontroller.h"
#include "internal/audiotomidi.h"

using namespace au::songtomidi;
using namespace muse::modularity;

static const std::string mname("songtomidi");

std::string SongToMidiModule::moduleName() const
{
    return mname;
}

void SongToMidiModule::resolveImports()
{
    auto cr = globalIoc()->resolve<muse::rcommand::ICommandsRegister>(mname);
    if (cr) {
        m_commandsRegister = std::make_shared<SongToMidiCommandsRegister>();
        cr->reg(m_commandsRegister);
    }
}

IContextSetup* SongToMidiModule::newContext(const ContextPtr& ctx) const
{
    return new SongToMidiContext(ctx);
}

void SongToMidiModule::onDeinit()
{
    if (m_commandsRegister) {
        if (auto cr = globalIoc()->resolve<muse::rcommand::ICommandsRegister>(mname)) {
            cr->unreg(m_commandsRegister);
        }
        m_commandsRegister.reset();
    }
}

void SongToMidiContext::registerExports()
{
    m_converter = std::make_shared<AudioToMidi>(iocContext());
    ioc()->registerExport<IAudioToMidi>(mname, m_converter);
}

void SongToMidiContext::resolveImports()
{
    auto cs = ioc()->resolve<muse::rcommand::ICommandsState>(mname);
    if (cs) {
        m_commandsState = std::make_shared<SongToMidiCommandsState>(iocContext());
        cs->reg(m_commandsState);
    }
}

void SongToMidiContext::onInit(const muse::IApplication::RunMode& mode)
{
    if (mode != muse::IApplication::RunMode::GuiApp) {
        return;
    }
    m_commandsController = std::make_shared<SongToMidiCommandsController>(iocContext());
    m_commandsController->init();
}

void SongToMidiContext::onDeinit()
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
    if (m_converter) {
        m_converter->cancel(); // and wait for the worker: it reads the project
        m_converter.reset();
    }
}
