/*
* Audacity: A Digital Audio Editor
*/
#pragma once

#include <QObject>

#include "global/async/asyncable.h"
#include "modularity/ioc.h"
#include "context/iglobalcontext.h"
#include "framework/rcommand/icommanddispatcher.h"

namespace au::projectscene {
//! daw/main: the "collapse all / expand all" toggle next to "Tracks" in the tracks panel title bar
class TracksCollapseModel : public QObject, public muse::Contextable, public muse::async::Asyncable
{
    Q_OBJECT

    Q_PROPERTY(bool allCollapsed READ allCollapsed NOTIFY allCollapsedChanged FINAL)
    Q_PROPERTY(bool hasTracks READ hasTracks NOTIFY allCollapsedChanged FINAL)

    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<muse::rcommand::ICommandDispatcher> dispatcher{ this };

public:
    explicit TracksCollapseModel(QObject* parent = nullptr);

    Q_INVOKABLE void init();
    Q_INVOKABLE void toggle();

    bool allCollapsed() const;
    bool hasTracks() const;

signals:
    void allCollapsedChanged();

private:
    void subscribe();
    void update();

    bool m_allCollapsed = false;
    bool m_hasTracks = false;
};
}
