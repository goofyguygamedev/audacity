/*
* Audacity: A Digital Audio Editor
*/

#pragma once

#include <memory>
#include <utility>

#include "framework/global/types/ret.h"
#include "framework/global/modularity/imoduleinterface.h"
#include "framework/global/async/channel.h"

#include "effectstypes.h"

struct EffectSettings;
namespace au::effects {
class IEffectViewController : MODULE_EXPORT_INTERFACE
{
    INTERFACE_ID(IEffectViewController)

public:
    virtual ~IEffectViewController() = default;

    virtual muse::Ret showEffect(const EffectId& effectId, const EffectInstanceId& instanceId) = 0;
    virtual void showEffect(const RealtimeEffectStatePtr& state) const = 0;
    virtual void hideEffect(const RealtimeEffectStatePtr& state) const = 0;

    // daw/main: the docked Effects strip (ADR-0034).
    //! Opens the effect's own window, also when the effects dock is on.
    virtual void showEffectInWindow(const RealtimeEffectStatePtr& state) const = 0;
    //! True when the effect's controls can be shown inside the dock (built-in effects and
    //! plugins shown with the generic UI; not plugins' own windows).
    virtual bool isDockable(const RealtimeEffectStatePtr& state) const = 0;
    //! The state's effect instance (made if needed) and its id, as effect views take it (-1 if none).
    //! The state only keeps a weak reference to its instance: keep the returned holder for as long
    //! as the id is used, or the instance (and its id) is gone.
    virtual std::pair<int, std::shared_ptr<void> > holdInstance(const RealtimeEffectStatePtr& state) const = 0;
    //! The track whose effects the dock shows while the track's effects section is open (-1: none).
    //! showEffect() sends that track's effects to the dock; other effects open their window.
    virtual void setDockTrack(TrackId trackId) = 0;
    //! showEffect() with the dock on sends the effect here instead of opening a window.
    virtual muse::async::Channel<RealtimeEffectStatePtr> dockShowRequested() const = 0;
    //! The last effect sent to the dock (for a dock made after the request).
    virtual RealtimeEffectStatePtr takePendingDockRequest() const = 0;
};
}
