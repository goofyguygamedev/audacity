/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030)
*/
#include "voicemidimodule.h"

#include "framework/global/modularity/ioc.h"

#include "internal/voiceinput.h"
#include "internal/voicemidicontroller.h"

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

void VoiceMidiModule::onInit(const muse::IApplication::RunMode&)
{
    m_input->init();
}

void VoiceMidiModule::onDeinit()
{
    if (m_input) {
        m_input->stop(); // before the live synth closes
    }
}

IContextSetup* VoiceMidiModule::newContext(const ContextPtr& ctx) const
{
    return new VoiceMidiContext(ctx, m_input);
}

void VoiceMidiContext::onInit(const muse::IApplication::RunMode& mode)
{
    if (mode != muse::IApplication::RunMode::GuiApp) {
        return;
    }
    m_controller = std::make_shared<VoiceMidiController>(iocContext(), m_input);
    m_controller->init();
}

void VoiceMidiContext::onDeinit()
{
    if (m_controller) {
        m_controller->deinit();
        m_controller.reset();
    }
}
