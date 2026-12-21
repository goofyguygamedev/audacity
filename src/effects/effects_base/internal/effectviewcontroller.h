/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "framework/global/modularity/ioc.h"

#include "../ieffectviewlaunchregister.h"

#include "../ieffectviewcontroller.h"
#include "../ieffectsprovider.h"
#include "../irealtimeeffectservice.h"
#include "../ieffectsconfiguration.h"

class EffectBase;
class EffectSettingsAccess;
class TrackList;

namespace au::effects {
class EffectViewController : public IEffectViewController, public muse::Contextable
{
    muse::GlobalInject<IEffectsProvider> effectsProvider;
    muse::GlobalInject<IEffectsConfiguration> configuration;

    muse::ContextInject<IRealtimeEffectService> realtimeEffectService{ this };
    muse::ContextInject<IEffectViewLaunchRegister> viewLaunchRegister{ this };

public:
    EffectViewController(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    muse::Ret showEffect(const EffectId& effectId, const EffectInstanceId& instanceId) override;

    void showEffect(const RealtimeEffectStatePtr& state) const override;
    void hideEffect(const RealtimeEffectStatePtr& state) const override;

    void showEffectInWindow(const RealtimeEffectStatePtr& state) const override;
    bool isDockable(const RealtimeEffectStatePtr& state) const override;
    std::pair<int, std::shared_ptr<void> > holdInstance(const RealtimeEffectStatePtr& state) const override;
    void setDockTrack(TrackId trackId) override;
    muse::async::Channel<RealtimeEffectStatePtr> dockShowRequested() const override;
    RealtimeEffectStatePtr takePendingDockRequest() const override;

private:
    mutable muse::async::Channel<RealtimeEffectStatePtr> m_dockShowRequested;
    mutable std::weak_ptr<RealtimeEffectState> m_pendingDockRequest;
    TrackId m_dockTrackId = -1;
};
}
