/*
* Audacity: A Digital Audio Editor
*
* daw/main: effect curves on audio clips and MIDI loop boxes (ADR-0015)
*/
#pragma once

#include <memory>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "context/iglobalcontext.h"
#include "effects/effects_base/ieffectviewcontroller.h"
#include "effects/effects_base/irealtimeeffectservice.h"
#include "trackedit/iprojecthistory.h"

#include "../ieffectcurves.h"

class AudacityProject;
class RealtimeEffectState;
class Track;

namespace au::effectcurves {
class Au3EffectCurves : public IEffectCurves, public muse::async::Asyncable, public muse::Contextable
{
    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<trackedit::IProjectHistory> projectHistory{ this };
    muse::ContextInject<effects::IRealtimeEffectService> realtimeEffectService{ this };
    muse::ContextInject<effects::IEffectViewController> effectViewController{ this };

public:
    explicit Au3EffectCurves(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    void init();

    std::vector<EffectCurveInfo> curves(trackedit::TrackId trackId, int64_t clipId) const override;
    bool addCurve(const EffectCurveOwner& owner, const std::string& effectId) override;
    void removeCurve(const EffectCurveOwner& owner, uint64_t curveId) override;
    void setCurvePoints(const EffectCurveOwner& owner, uint64_t curveId, const std::vector<double>& points, bool commit) override;
    void showCurveEffect(trackedit::TrackId trackId, uint64_t curveId) override;
    muse::async::Notification curvesChanged() const override;

private:
    AudacityProject* au3Project() const;
    Track* findTrack(trackedit::TrackId trackId) const;
    std::shared_ptr<RealtimeEffectState> findState(Track& track, uint64_t curveId) const;
    //! The points of a curve, or null
    std::vector<double>* findPoints(const EffectCurveOwner& owner, uint64_t curveId) const;
    bool trackUsesCurve(Track& track, uint64_t curveId) const;

    void rebuildAll();
    void rebuild(trackedit::TrackId trackId);

    muse::async::Notification m_curvesChanged;
};
}
