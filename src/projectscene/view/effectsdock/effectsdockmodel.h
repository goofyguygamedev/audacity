/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

// daw/main: the docked Effects strip at the bottom of the project page (ADR-0034).
// One row per realtime effect of every track (in track order) and of the master,
// so the strip can show each track's effects together in one box.

#include <QAbstractListModel>
#include <QColor>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/rcommand/icommanddispatcher.h"

#include "context/iglobalcontext.h"
#include "effects/effects_base/effectstypes.h"
#include "effects/effects_base/ieffectsconfiguration.h"
#include "effects/effects_base/ieffectsprovider.h"
#include "effects/effects_base/ieffectviewcontroller.h"
#include "effects/effects_base/irealtimeeffectservice.h"
#include "projectscene/iprojectsceneconfiguration.h"
#include "internal/irealtimeeffectpaneltrackselection.h"

namespace au::projectscene {
class EffectsDockModel : public QAbstractListModel, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    Q_PROPERTY(bool dockEnabled READ dockEnabled WRITE setDockEnabled NOTIFY dockEnabledChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int trackCount READ trackCount NOTIFY countChanged)
    Q_PROPERTY(bool hasProject READ hasProject NOTIFY hasProjectChanged)
    //! The page's copy: tells the effect view controller which track the dock shows
    Q_PROPERTY(bool controlsDock READ controlsDock WRITE setControlsDock NOTIFY controlsDockChanged)
    //! Whether the selected track's effects section is open on the side
    Q_PROPERTY(bool effectsSectionOpen READ effectsSectionOpen WRITE setEffectsSectionOpen NOTIFY effectsSectionOpenChanged)

    muse::GlobalInject<effects::IEffectsConfiguration> effectsConfiguration;
    muse::GlobalInject<effects::IEffectsProvider> effectsProvider;
    muse::GlobalInject<IProjectSceneConfiguration> projectSceneConfiguration;

    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<effects::IRealtimeEffectService> realtimeEffectService{ this };
    muse::ContextInject<effects::IEffectViewController> effectViewController{ this };
    muse::ContextInject<IRealtimeEffectPanelTrackSelection> trackSelection{ this };
    muse::ContextInject<muse::rcommand::ICommandDispatcher> commandDispatcher{ this };

public:
    explicit EffectsDockModel(QObject* parent = nullptr);

    Q_INVOKABLE void load();

    Q_INVOKABLE void setActive(int row, bool active);
    Q_INVOKABLE void openInWindow(int row);
    Q_INVOKABLE void removeEffect(int row);
    Q_INVOKABLE void moveEffect(int row, int delta);
    Q_INVOKABLE void setDockOpen(bool open);

    bool dockEnabled() const;
    void setDockEnabled(bool enabled);

    int count() const;
    int trackCount() const;
    bool hasProject() const;

    bool controlsDock() const;
    void setControlsDock(bool controls);
    bool effectsSectionOpen() const;
    void setEffectsSectionOpen(bool open);

    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex& index, int role) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;

signals:
    void dockEnabledChanged();
    void countChanged();
    void hasProjectChanged();
    void controlsDockChanged();
    void effectsSectionOpenChanged();

    //! Scroll to this row and flash it (an effect was opened while the dock is on).
    void revealRequested(int row);

private:
    enum Roles {
        rEffectState = Qt::UserRole + 1,
        rInstanceId,
        rEffectName,
        rTrackId,
        rTrackName,
        rTrackColor,
        rIsMaster,
        rIsActive,
        rFirstInTrack,
        rLastInTrack,
        rIndexInTrack,
        rEffectsInTrack,
        rDockable,
        rAvailable,
    };

    struct Item {
        effects::RealtimeEffectStatePtr state;
        effects::TrackId trackId = -1;
        QString trackName;
        QColor trackColor;
        QString effectName;
        int instanceId = -1;
        std::shared_ptr<void> instanceHolder; // the state only holds its instance weakly
        bool firstInTrack = false;
        bool lastInTrack = false;
        int indexInTrack = 0;
        int effectsInTrack = 0;
        bool dockable = false;
        bool available = false;
    };

    void onProjectChanged();
    void scheduleRefresh();
    void refresh();
    std::vector<Item> collect() const;
    void reveal(const effects::RealtimeEffectStatePtr& state);
    int rowOf(const effects::RealtimeEffectStatePtr& state) const;
    bool validRow(int row) const;
    void updateDockTrack();

    std::vector<Item> m_items;
    std::weak_ptr<effects::RealtimeEffectState> m_pendingReveal;
    bool m_refreshScheduled = false;
    bool m_controlsDock = false;
    bool m_effectsSectionOpen = false;
};
}
