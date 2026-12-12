/*
* Audacity: A Digital Audio Editor
*
* daw/main: effect curves on audio clips and MIDI loop boxes (ADR-0015)
*/
#pragma once

#include <memory>

#include "modularity/imodulesetup.h"

namespace au::effectcurves {
class Au3EffectCurves;

class EffectCurvesModule : public muse::modularity::IModuleSetup
{
public:
    std::string moduleName() const override;

    muse::modularity::IContextSetup* newContext(const muse::modularity::ContextPtr& ctx) const override;
};

class EffectCurvesContext : public muse::modularity::IContextSetup
{
public:
    EffectCurvesContext(const muse::modularity::ContextPtr& ctx)
        : muse::modularity::IContextSetup(ctx) {}

    void registerExports() override;
    void onInit(const muse::IApplication::RunMode& mode) override;

private:
    std::shared_ptr<Au3EffectCurves> m_curves;
};
}
