/*
* Audacity: A Digital Audio Editor
*
* daw/main: effect curves on audio clips and MIDI loop boxes (ADR-0015)
*/
#include "effectcurvesmodule.h"

#include "framework/global/modularity/ioc.h"

#include "internal/au3effectcurves.h"

using namespace au::effectcurves;
using namespace muse::modularity;

static const std::string mname("effectcurves");

std::string EffectCurvesModule::moduleName() const
{
    return mname;
}

IContextSetup* EffectCurvesModule::newContext(const ContextPtr& ctx) const
{
    return new EffectCurvesContext(ctx);
}

void EffectCurvesContext::registerExports()
{
    m_curves = std::make_shared<Au3EffectCurves>(iocContext());
    ioc()->registerExport<IEffectCurves>(mname, m_curves);
}

void EffectCurvesContext::onInit(const muse::IApplication::RunMode& mode)
{
    if (mode == muse::IApplication::RunMode::AudioPluginRegistration) {
        return;
    }
    m_curves->init();
}
