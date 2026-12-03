/*
* Audacity: A Digital Audio Editor
*
* daw/main: the project's musical key in the playback toolbar.
*/
#include "playbacktoolbarkeyitem.h"

#include <QVariantMap>

#include "translation.h"

using namespace au::playback;
using au::trackedit::MusicalKey;

namespace {
// Conventional spellings: flats for the flat major keys, sharps for C♯/G♯ minor
const char16_t* const MAJOR_TONICS[12] = {
    u"C", u"D♭", u"D", u"E♭", u"E", u"F", u"F♯", u"G", u"A♭", u"A", u"B♭", u"B"
};
const char16_t* const MINOR_TONICS[12] = {
    u"C", u"C♯", u"D", u"E♭", u"E", u"F", u"F♯", u"G", u"G♯", u"A", u"B♭", u"B"
};
}

PlaybackToolBarKeyItem::PlaybackToolBarKeyItem(const muse::rcommand::CommandInfo& info,
                                               muse::uicomponents::ToolBarItemType::Type type,
                                               QObject* parent)
    : muse::uicomponents::ToolBarItem(info, type, parent)
{
    globalContext()->currentTrackeditProjectChanged().onNotify(this, [this](){
        onProjectChanged();
    });

    onProjectChanged();
}

int PlaybackToolBarKeyItem::currentIndex() const
{
    return m_currentIndex;
}

void PlaybackToolBarKeyItem::setCurrentIndex(int index)
{
    if (index == m_currentIndex || index < 0 || index >= OptionCount) {
        return;
    }

    auto project = globalContext()->currentTrackeditProject();
    if (!project) {
        return;
    }

    // The project notifies musicalKeyChanged, which updates m_currentIndex
    project->setMusicalKey(keyForIndex(index));
}

QVariantList PlaybackToolBarKeyItem::keyOptions() const
{
    QVariantList options;
    for (int i = 0; i < OptionCount; ++i) {
        QVariantMap option;
        option["text"] = keyName(keyForIndex(i));
        option["value"] = i;
        options.append(option);
    }
    return options;
}

int PlaybackToolBarKeyItem::indexForKey(const MusicalKey& key)
{
    if (!key.isSet()) {
        return 0;
    }
    return 1 + key.tonic + (key.minor ? 12 : 0);
}

MusicalKey PlaybackToolBarKeyItem::keyForIndex(int index)
{
    if (index <= 0 || index >= OptionCount) {
        return MusicalKey {};
    }
    const int i = index - 1;
    return MusicalKey { i % 12, i >= 12 };
}

QString PlaybackToolBarKeyItem::keyName(const MusicalKey& key)
{
    if (!key.isSet()) {
        //: Musical key setting when no key is chosen
        return muse::qtrc("playback", "No key");
    }
    if (key.minor) {
        //: %1 is a note name such as "C♯". Musical key, e.g. "C♯ minor"
        return muse::qtrc("playback", "%1 minor").arg(QString::fromUtf16(MINOR_TONICS[key.tonic]));
    }
    //: %1 is a note name such as "E♭". Musical key, e.g. "E♭ major"
    return muse::qtrc("playback", "%1 major").arg(QString::fromUtf16(MAJOR_TONICS[key.tonic]));
}

void PlaybackToolBarKeyItem::onProjectChanged()
{
    auto project = globalContext()->currentTrackeditProject();
    if (!project) {
        return;
    }

    project->musicalKeyChanged().onReceive(this, [this](const MusicalKey&) {
        updateValue();
    });

    updateValue();
}

void PlaybackToolBarKeyItem::updateValue()
{
    auto project = globalContext()->currentTrackeditProject();
    if (!project) {
        return;
    }

    const int index = indexForKey(project->musicalKey());
    if (index != m_currentIndex) {
        m_currentIndex = index;
        emit currentIndexChanged();
    }
}
