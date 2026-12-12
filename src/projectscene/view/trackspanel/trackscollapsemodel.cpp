/*
* Audacity: A Digital Audio Editor
*/
#include "trackscollapsemodel.h"

#include "../../projectscenecommands.h"

using namespace au::projectscene;

TracksCollapseModel::TracksCollapseModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

void TracksCollapseModel::init()
{
    globalContext()->currentProjectChanged().onNotify(this, [this]() {
        subscribe();
    }, muse::async::Asyncable::Mode::SetReplace);

    subscribe();
}

void TracksCollapseModel::subscribe()
{
    const project::IAudacityProjectPtr project = globalContext()->currentProject();
    const IProjectViewStatePtr viewState = project ? project->viewState() : nullptr;
    if (viewState) {
        // Collapsing, expanding, adding or removing a track changes the total height
        viewState->totalTrackHeight().ch.onReceive(this, [this](int) {
            update();
        }, muse::async::Asyncable::Mode::SetReplace);
    }

    update();
}

void TracksCollapseModel::update()
{
    bool all = false;
    bool has = false;

    const project::IAudacityProjectPtr project = globalContext()->currentProject();
    const IProjectViewStatePtr viewState = project ? project->viewState() : nullptr;
    const auto trackeditProject = globalContext()->currentTrackeditProject();
    if (viewState && trackeditProject) {
        const trackedit::TrackIdList tracks = trackeditProject->trackIdList();
        has = !tracks.empty();
        all = has;
        for (const trackedit::TrackId& id : tracks) {
            if (!viewState->isTrackCollapsed(id).val) {
                all = false;
                break;
            }
        }
    }

    if (all == m_allCollapsed && has == m_hasTracks) {
        return;
    }
    m_allCollapsed = all;
    m_hasTracks = has;
    emit allCollapsedChanged();
}

void TracksCollapseModel::toggle()
{
    dispatcher()->dispatch(m_allCollapsed ? PROJECTSCENE_EXPAND_ALL_TRACKS_COMMAND : PROJECTSCENE_COLLAPSE_ALL_TRACKS_COMMAND);
}

bool TracksCollapseModel::allCollapsed() const
{
    return m_allCollapsed;
}

bool TracksCollapseModel::hasTracks() const
{
    return m_hasTracks;
}
