/*
 * Audacity: A Digital Audio Editor
 */
#include "effectsdockmodel.h"

#include <algorithm>

#include <QTimer>

#include "framework/dockwindow/dockcommands.h"
#include "framework/global/log.h"
#include "framework/global/translation.h"

#include "au3-realtime-effects/RealtimeEffectState.h"
#include "au3wrap/internal/wxtypes_convert.h"

#include "effects/effects_base/effectsdocktypes.h"
#include "trackedit/itrackeditproject.h"

using namespace au::projectscene;
using namespace au::effects;

EffectsDockModel::EffectsDockModel(QObject* parent)
    : QAbstractListModel(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

void EffectsDockModel::load()
{
    effectsConfiguration()->effectsDockEnabledChanged().onNotify(this, [this] {
        emit dockEnabledChanged();
        updateDockTrack();
    });

    trackSelection()->selectedTrackIdChanged().onNotify(this, [this] {
        refresh();
        updateDockTrack();
    });

    globalContext()->currentTrackeditProjectChanged().onNotify(this, [this] {
        onProjectChanged();
    });

    realtimeEffectService()->realtimeEffectAdded().onReceive(this, [this](TrackId, RealtimeEffectStatePtr) {
        scheduleRefresh();
    });
    realtimeEffectService()->realtimeEffectRemoved().onReceive(this, [this](TrackId, RealtimeEffectStatePtr) {
        scheduleRefresh();
    });
    realtimeEffectService()->realtimeEffectReplaced().onReceive(this, [this](TrackId, EffectChainLinkIndex, RealtimeEffectStatePtr) {
        scheduleRefresh();
    });
    realtimeEffectService()->realtimeEffectMoved().onReceive(this, [this](TrackId, EffectChainLinkIndex, EffectChainLinkIndex) {
        scheduleRefresh();
    });
    realtimeEffectService()->realtimeEffectStackChanged().onReceive(this, [this](TrackId) {
        scheduleRefresh();
    });

    realtimeEffectService()->isActiveChanged().onReceive(this, [this](RealtimeEffectStatePtr state) {
        const int row = rowOf(state);
        if (row >= 0) {
            emit dataChanged(index(row), index(row), { rIsActive });
        }
    });
    realtimeEffectService()->effectSettingsChanged().onNotify(this, [this] {
        if (!m_items.empty()) {
            emit dataChanged(index(0), index(static_cast<int>(m_items.size()) - 1), { rIsActive });
        }
    });

    effectViewController()->dockShowRequested().onReceive(this, [this](RealtimeEffectStatePtr state) {
        effectViewController()->takePendingDockRequest();
        reveal(state);
    });

    onProjectChanged();
    updateDockTrack();

    // An effect may have been opened before this dock was made.
    if (const RealtimeEffectStatePtr pending = effectViewController()->takePendingDockRequest()) {
        reveal(pending);
    }
}

void EffectsDockModel::onProjectChanged()
{
    if (const trackedit::ITrackeditProjectPtr project = globalContext()->currentTrackeditProject()) {
        project->trackAdded().onReceive(this, [this](const trackedit::Track&) { scheduleRefresh(); });
        project->trackRemoved().onReceive(this, [this](const trackedit::Track&) { scheduleRefresh(); });
        project->trackMoved().onReceive(this, [this](const trackedit::Track&, int) { scheduleRefresh(); });
        project->trackChanged().onReceive(this, [this](const trackedit::Track&) { scheduleRefresh(); });
        project->tracksChanged().onReceive(this, [this](const std::vector<trackedit::Track>&) { scheduleRefresh(); });
    }

    refresh();
    emit hasProjectChanged();
}

void EffectsDockModel::scheduleRefresh()
{
    // Several notifications arrive for one edit (and undo replaces whole stacks): refresh once.
    if (m_refreshScheduled) {
        return;
    }
    m_refreshScheduled = true;
    QTimer::singleShot(0, this, [this] {
        m_refreshScheduled = false;
        refresh();
    });
}

std::vector<EffectsDockModel::Item> EffectsDockModel::collect() const
{
    std::vector<Item> items;

    const trackedit::ITrackeditProjectPtr project = globalContext()->currentTrackeditProject();
    if (!project) {
        return items;
    }

    auto addStack = [&](TrackId trackId, const QString& trackName, const QColor& color) {
        const auto stack = realtimeEffectService()->effectStack(trackId);
        if (!stack.has_value() || stack->empty()) {
            return;
        }
        const int n = static_cast<int>(stack->size());
        for (int i = 0; i < n; ++i) {
            const RealtimeEffectStatePtr& state = (*stack)[i];
            if (!state) {
                continue;
            }
            Item item;
            item.state = state;
            item.trackId = trackId;
            item.trackName = trackName;
            item.trackColor = color;
            item.indexInTrack = i;
            item.effectsInTrack = n;
            item.firstInTrack = i == 0;
            item.lastInTrack = i == n - 1;
            item.available = realtimeEffectService()->isAvailable(state);

            const EffectId effectId = au::au3::wxToString(state->GetID());
            const bool known = effectsProvider()->meta(effectId).isValid();
            const QString name = QString::fromStdString(effectsProvider()->effectName(effectId.toStdString()));
            item.effectName = known ? name : muse::qtrc("effects", "Missing - “%1”").arg(name);

            if (item.available) {
                // Reuse the instance already held by this row (a new one would have a new id).
                const auto it = std::find_if(m_items.begin(), m_items.end(), [&](const Item& old) {
                    return old.state == state && old.instanceHolder;
                });
                if (it != m_items.end()) {
                    item.instanceId = it->instanceId;
                    item.instanceHolder = it->instanceHolder;
                } else {
                    auto [id, holder] = effectViewController()->holdInstance(state);
                    item.instanceId = id;
                    item.instanceHolder = std::move(holder);
                }
                item.dockable = item.instanceId >= 0 && effectViewController()->isDockable(state);
            }
            items.push_back(std::move(item));
        }
    };

    // Only the track whose effects section is open on the side (the user's choice, 2026-12-21).
    const std::optional<trackedit::TrackId> selected = trackSelection()->selectedTrackId();
    if (!selected.has_value()) {
        return items;
    }
    if (const std::optional<trackedit::Track> track = project->track(*selected)) {
        const QColor color = projectSceneConfiguration()->clipColor(track->colorIndex).toQColor();
        addStack(static_cast<TrackId>(track->id), track->title.toQString(), color);
    }

    return items;
}

void EffectsDockModel::refresh()
{
    std::vector<Item> next = collect();

    auto sameKey = [](const Item& a, const Item& b) {
        return a.state == b.state && a.trackId == b.trackId;
    };
    auto contains = [&](const std::vector<Item>& list, const Item& item) {
        return std::any_of(list.begin(), list.end(), [&](const Item& x) { return sameKey(x, item); });
    };

    const int oldCount = static_cast<int>(m_items.size());

    // Keep the delegates (and so the effect views in them) of effects that stay: remove the
    // rows that went, insert the new ones; reset only when the order of the others changed.
    for (int i = static_cast<int>(m_items.size()) - 1; i >= 0; --i) {
        if (!contains(next, m_items[i])) {
            beginRemoveRows(QModelIndex(), i, i);
            m_items.erase(m_items.begin() + i);
            endRemoveRows();
        }
    }

    std::vector<Item> kept;
    for (const Item& item : next) {
        if (contains(m_items, item)) {
            kept.push_back(item);
        }
    }
    bool sameOrder = kept.size() == m_items.size();
    for (size_t i = 0; sameOrder && i < kept.size(); ++i) {
        sameOrder = sameKey(kept[i], m_items[i]);
    }

    if (!sameOrder) {
        beginResetModel();
        m_items = std::move(next);
        endResetModel();
    } else {
        for (size_t j = 0; j < next.size(); ++j) {
            if (j >= m_items.size() || !sameKey(m_items[j], next[j])) {
                beginInsertRows(QModelIndex(), static_cast<int>(j), static_cast<int>(j));
                m_items.insert(m_items.begin() + j, next[j]);
                endInsertRows();
            }
        }
        m_items = std::move(next);
        if (!m_items.empty()) {
            emit dataChanged(index(0), index(static_cast<int>(m_items.size()) - 1));
        }
    }

    if (oldCount != static_cast<int>(m_items.size())) {
        emit countChanged();
    }

    if (const RealtimeEffectStatePtr pending = m_pendingReveal.lock()) {
        const int row = rowOf(pending);
        if (row >= 0) {
            m_pendingReveal.reset();
            emit revealRequested(row);
        }
    }
}

void EffectsDockModel::reveal(const RealtimeEffectStatePtr& state)
{
    int row = rowOf(state);
    if (row < 0) {
        // Just added: its notification may not have been handled yet.
        refresh();
        row = rowOf(state);
    }
    if (row >= 0) {
        emit revealRequested(row);
    } else {
        m_pendingReveal = state;
    }
}

int EffectsDockModel::rowOf(const RealtimeEffectStatePtr& state) const
{
    if (!state) {
        return -1;
    }
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (m_items[i].state == state) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool EffectsDockModel::validRow(int row) const
{
    return row >= 0 && row < static_cast<int>(m_items.size());
}

void EffectsDockModel::setDockOpen(bool open)
{
    commandDispatcher()->dispatch(muse::dock::DOCK_SET_OPEN_COMMAND, {
        { "dock_name", muse::Val(std::string(effects::EFFECTS_DOCK_PANEL_NAME)) },
        { "open", muse::Val(open) },
    });
}

bool EffectsDockModel::controlsDock() const
{
    return m_controlsDock;
}

void EffectsDockModel::setControlsDock(bool controls)
{
    if (m_controlsDock == controls) {
        return;
    }
    m_controlsDock = controls;
    emit controlsDockChanged();
    updateDockTrack();
}

bool EffectsDockModel::effectsSectionOpen() const
{
    return m_effectsSectionOpen;
}

void EffectsDockModel::setEffectsSectionOpen(bool open)
{
    if (m_effectsSectionOpen == open) {
        return;
    }
    m_effectsSectionOpen = open;
    emit effectsSectionOpenChanged();
    updateDockTrack();
}

void EffectsDockModel::updateDockTrack()
{
    // Only the page's own copy tells the controller (the one that opens and closes the dock).
    if (!m_controlsDock) {
        return;
    }
    const std::optional<trackedit::TrackId> selected = trackSelection()->selectedTrackId();
    const bool shows = dockEnabled() && m_effectsSectionOpen && selected.has_value();
    effectViewController()->setDockTrack(shows ? static_cast<TrackId>(*selected) : -1);
}

void EffectsDockModel::setActive(int row, bool active)
{
    if (validRow(row)) {
        realtimeEffectService()->setIsActive(m_items[row].state, active);
    }
}

void EffectsDockModel::openInWindow(int row)
{
    if (validRow(row)) {
        effectViewController()->showEffectInWindow(m_items[row].state);
    }
}

void EffectsDockModel::removeEffect(int row)
{
    if (!validRow(row)) {
        return;
    }
    const Item item = m_items[row];
    effectViewController()->hideEffect(item.state);
    realtimeEffectService()->removeRealtimeEffect(item.trackId, item.state);
}

void EffectsDockModel::moveEffect(int row, int delta)
{
    if (!validRow(row)) {
        return;
    }
    const Item& item = m_items[row];
    const int target = item.indexInTrack + delta;
    if (target < 0 || target >= item.effectsInTrack || delta == 0) {
        return;
    }
    realtimeEffectService()->moveRealtimeEffect(item.state, target);
}

bool EffectsDockModel::dockEnabled() const
{
    return effectsConfiguration()->effectsDockEnabled();
}

void EffectsDockModel::setDockEnabled(bool enabled)
{
    if (enabled == dockEnabled()) {
        return;
    }
    effectsConfiguration()->setEffectsDockEnabled(enabled);
}

int EffectsDockModel::count() const
{
    return static_cast<int>(m_items.size());
}

int EffectsDockModel::trackCount() const
{
    int n = 0;
    for (const Item& item : m_items) {
        n += item.firstInTrack ? 1 : 0;
    }
    return n;
}

bool EffectsDockModel::hasProject() const
{
    return globalContext()->currentTrackeditProject() != nullptr;
}

QHash<int, QByteArray> EffectsDockModel::roleNames() const
{
    return {
        { rEffectState, "effectState" },
        { rInstanceId, "instanceId" },
        { rEffectName, "effectName" },
        { rTrackId, "trackId" },
        { rTrackName, "trackName" },
        { rTrackColor, "trackColor" },
        { rIsMaster, "isMaster" },
        { rIsActive, "isActive" },
        { rFirstInTrack, "firstInTrack" },
        { rLastInTrack, "lastInTrack" },
        { rIndexInTrack, "indexInTrack" },
        { rEffectsInTrack, "effectsInTrack" },
        { rDockable, "dockable" },
        { rAvailable, "available" },
    };
}

QVariant EffectsDockModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || !validRow(index.row())) {
        return {};
    }
    const Item& item = m_items[index.row()];
    switch (role) {
    case rEffectState: return QString::number(reinterpret_cast<uintptr_t>(item.state.get()));
    case rInstanceId: return item.instanceId;
    case rEffectName: return item.effectName;
    case rTrackId: return static_cast<int>(item.trackId);
    case rTrackName: return item.trackName;
    case rTrackColor: return item.trackColor;
    case rIsMaster: return item.trackId == IRealtimeEffectService::masterTrackId;
    case rIsActive: return realtimeEffectService()->isActive(item.state);
    case rFirstInTrack: return item.firstInTrack;
    case rLastInTrack: return item.lastInTrack;
    case rIndexInTrack: return item.indexInTrack;
    case rEffectsInTrack: return item.effectsInTrack;
    case rDockable: return item.dockable;
    case rAvailable: return item.available;
    }
    return {};
}

int EffectsDockModel::rowCount(const QModelIndex&) const
{
    return static_cast<int>(m_items.size());
}
