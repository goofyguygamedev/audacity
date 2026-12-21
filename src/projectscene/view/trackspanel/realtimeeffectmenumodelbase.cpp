/*
 * Audacity: A Digital Audio Editor
 */
#include "realtimeeffectmenumodelbase.h"
#include "effects/effects_base/effectscommands.h"
#include "effects/effects_base/irealtimeeffectservice.h"

using namespace au::projectscene;
using namespace muse::uicomponents;

RealtimeEffectMenuModelBase::RealtimeEffectMenuModelBase(QObject* parent)
    : AbstractMenuModel(parent)
{
}

void RealtimeEffectMenuModelBase::init()
{
    effectsMenuProvider()->effectMenusChanged().onNotify(this, [this] {
        m_menuIsUpToDate = false;
    });

    trackSelection()->selectedTrackIdChanged().onNotify(this, [this]
    {
        beginResetModel();
        endResetModel();
        onSelectedTrackIdChanged();
    });
}

void RealtimeEffectMenuModelBase::load()
{
    if (!m_menuIsUpToDate) {
        doPopulateMenu();
        m_menuIsUpToDate = true;
    }
    AbstractMenuModel::load();
}

muse::uicomponents::MenuItemList RealtimeEffectMenuModelBase::effectMenus()
{
    return effectsMenuProvider()->realtimeEffectMenu(*this);
}

MenuItem* RealtimeEffectMenuModelBase::makeEffectItem(const effects::EffectId& effectId)
{
    const muse::rcommand::CommandInfo& info = commandsRegister()->commandInfo(effects::makeEffectOpenCommand(effectId));

    MenuItem* item = new MenuItem(this);
    item->setId(effectId.toQString());
    item->setTitle(info.title);
    item->setDescription(info.description);
    item->setEnabled(true);
    return item;
}

std::optional<au::trackedit::TrackId> RealtimeEffectMenuModelBase::trackId() const
{
    if (m_isMasterTrack) {
        return au::effects::IRealtimeEffectService::masterTrackId;
    }
    if (m_targetTrackId >= 0) { // daw/main (ADR-0034)
        return static_cast<au::trackedit::TrackId>(m_targetTrackId);
    }
    return trackSelection()->selectedTrackId();
}

void RealtimeEffectMenuModelBase::setTargetTrackId(int trackId)
{
    if (m_targetTrackId == trackId) {
        return;
    }
    m_targetTrackId = trackId;
    emit targetTrackIdChanged();
}

void RealtimeEffectMenuModelBase::prop_setIsMasterTrack(bool isMasterTrack)
{
    if (m_isMasterTrack == isMasterTrack) {
        return;
    }
    m_isMasterTrack = isMasterTrack;
    emit isMasterTrackChanged();
}
