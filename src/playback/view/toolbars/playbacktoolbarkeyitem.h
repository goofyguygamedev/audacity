/*
* Audacity: A Digital Audio Editor
*
* daw/main: the project's musical key in the playback toolbar.
*/
#pragma once

#include <QString>
#include <QVariantList>

#include "modularity/ioc.h"
#include "context/iglobalcontext.h"
#include "trackedit/trackedittypes.h"

#include "uicomponents/qml/Muse/UiComponents/toolbaritem.h"

namespace au::playback {
class PlaybackToolBarKeyItem : public muse::uicomponents::ToolBarItem
{
    Q_OBJECT

    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged FINAL)
    Q_PROPERTY(QVariantList keyOptions READ keyOptions CONSTANT FINAL)

    muse::ContextInject<context::IGlobalContext> globalContext{ this };

public:
    explicit PlaybackToolBarKeyItem(const muse::rcommand::CommandInfo& info, muse::uicomponents::ToolBarItemType::Type type,
                                    QObject* parent = nullptr);

    int currentIndex() const;
    void setCurrentIndex(int index);

    QVariantList keyOptions() const;

    //! Dropdown order: 0 = no key, 1..12 = C..B major, 13..24 = C..B minor
    static constexpr int OptionCount = 25;
    static int indexForKey(const trackedit::MusicalKey& key);
    static trackedit::MusicalKey keyForIndex(int index);
    //! "No key", "F♯ major", "B♭ minor", ...
    static QString keyName(const trackedit::MusicalKey& key);

signals:
    void currentIndexChanged();

private:
    void onProjectChanged();
    void updateValue();

    int m_currentIndex = 0;
};
}
