/*
* Audacity: A Digital Audio Editor
*/
#include "effectviewcontroller.h"
#include "effectsutils.h"

#include "au3wrap/internal/wxtypes_convert.h"

#include "au3-effects/Effect.h"
#include "au3-effects/EffectPlugin.h"
#include "au3-components/EffectInterface.h"
#include "au3-effects/EffectManager.h"
#include "au3-realtime-effects/RealtimeEffectState.h"

#include "framework/global/log.h"

namespace au::effects {
namespace {
IEffectViewLauncherPtr getLauncher(const EffectId& effectId, const IEffectsProvider& effectsProvider,
                                   const IEffectViewLaunchRegister& launchRegister)
{
    const auto family = effectsProvider.meta(effectId).family;
    const auto launcher = launchRegister.launcher(family);
    IF_ASSERT_FAILED(launcher) {
        LOGE() << "not found launcher for family:" << utils::effectFamilyToString(family);
        return {};
    }
    return launcher;
}

void callOnLauncher(const RealtimeEffectStatePtr& state, const IEffectsProvider& effectsProvider,
                    const IEffectViewLaunchRegister& launchRegister,
                    std::function<void(const IEffectViewLauncher&, const RealtimeEffectStatePtr&)> func)
{
    IF_ASSERT_FAILED(state) {
        return;
    }
    if (const auto launcher = getLauncher(au::au3::wxToString(state->GetID()), effectsProvider, launchRegister)) {
        func(*launcher, state);
    }
}
}

muse::Ret EffectViewController::showEffect(const EffectId& effectId, const EffectInstanceId& instanceId)
{
    LOGD() << "try open effect: " << effectId << ", instanceId: " << instanceId;

    if (!effectsProvider()->loadEffect(effectId)) {
        return muse::make_ret(muse::Ret::Code::NotSupported);
    }

    const auto launcher = getLauncher(effectId, *effectsProvider(), *viewLaunchRegister());
    if (!launcher) {
        return muse::make_ret(muse::Ret::Code::NotSupported);
    }

    const muse::Ret ret = launcher->showEffect(instanceId);

    LOGD() << "open ret: " << ret.toString();
    return ret;
}

void EffectViewController::showEffect(const RealtimeEffectStatePtr& state) const
{
    if (!realtimeEffectService()->isAvailable(state)) {
        return;
    }

    // daw/main: with the effects dock on, the effects of the track it shows open there (ADR-0034)
    if (m_dockTrackId >= 0 && configuration()->effectsDockEnabled() && isDockable(state)
        && realtimeEffectService()->trackId(state) == m_dockTrackId) {
        m_pendingDockRequest = state;
        m_dockShowRequested.send(state);
        return;
    }

    showEffectInWindow(state);
}

void EffectViewController::showEffectInWindow(const RealtimeEffectStatePtr& state) const
{
    if (!realtimeEffectService()->isAvailable(state)) {
        return;
    }

    callOnLauncher(state, *effectsProvider(), *viewLaunchRegister(),
                   [](const IEffectViewLauncher& launcher, const RealtimeEffectStatePtr& state) {
        launcher.showRealtimeEffect(state);
    });
}

void EffectViewController::hideEffect(const RealtimeEffectStatePtr& state) const
{
    if (!realtimeEffectService()->isAvailable(state)) {
        return;
    }

    callOnLauncher(state, *effectsProvider(), *viewLaunchRegister(),
                   [](const IEffectViewLauncher& launcher, const RealtimeEffectStatePtr& state) {
        launcher.hideRealtimeEffect(state);
    });
}

// daw/main: the docked Effects strip (ADR-0034)
bool EffectViewController::isDockable(const RealtimeEffectStatePtr& state) const
{
    if (!state) {
        return false;
    }

    const EffectId effectId = au::au3::wxToString(state->GetID());
    const EffectFamily family = effectsProvider()->meta(effectId).family;

    // Same choice as RealtimeEffectViewerDialogModel::viewerComponentType: built-in views and the
    // generated (generic) UI are plain QML and can live in the dock; plugins' own windows can't.
    if (family == EffectFamily::Builtin) {
        return true;
    }
#ifdef Q_OS_MACOS
    if (family == EffectFamily::AudioUnit) {
        return false;
    }
#endif

    const IEffectViewLauncherPtr launcher = viewLaunchRegister()->launcher(family);
    const bool vendorUiSupported = launcher ? launcher->vendorUiSupported(effectId) : true;
    const bool useVendorUi = configuration()->effectUIMode(effectId) == EffectUIMode::VendorUI && vendorUiSupported;
    return !useVendorUi;
}

std::pair<int, std::shared_ptr<void> > EffectViewController::holdInstance(const RealtimeEffectStatePtr& state) const
{
    if (!state) {
        return { -1, nullptr };
    }
    const auto instance = std::dynamic_pointer_cast<effects::EffectInstance>(state->GetInstance());
    if (!instance) {
        return { -1, nullptr };
    }
    return { static_cast<int>(instance->id()), instance };
}

void EffectViewController::setDockTrack(TrackId trackId)
{
    m_dockTrackId = trackId;
}

muse::async::Channel<RealtimeEffectStatePtr> EffectViewController::dockShowRequested() const
{
    return m_dockShowRequested;
}

RealtimeEffectStatePtr EffectViewController::takePendingDockRequest() const
{
    RealtimeEffectStatePtr state = m_pendingDockRequest.lock();
    m_pendingDockRequest.reset();
    return state;
}
}
