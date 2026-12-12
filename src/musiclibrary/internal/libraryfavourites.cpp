/*
* Audacity: A Digital Audio Editor
*
* daw/main: favourite and recently used Library items (ADR-0021)
*/
#include "libraryfavourites.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include "framework/global/log.h"

using namespace au::musiclibrary;

QString LibraryFavourites::filePath() const
{
    return globalConfiguration() ? (globalConfiguration()->userAppDataPath() + "/library-favourites.json").toQString() : QString();
}

void LibraryFavourites::load() const
{
    if (m_loaded) {
        return;
    }
    m_loaded = true;
    QFile file(filePath());
    if (file.open(QIODevice::ReadOnly)) {
        m_data = parseLibraryUserData(file.readAll());
    }
}

void LibraryFavourites::save()
{
    const QString path = filePath();
    if (path.isEmpty()) {
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(serializeLibraryUserData(m_data)) < 0 || !file.commit()) {
        LOGW() << "Couldn't save the Library favourites to " << path;
    }
}

bool LibraryFavourites::isFavourite(const std::string& key) const
{
    load();
    return std::find(m_data.favourites.begin(), m_data.favourites.end(), key) != m_data.favourites.end();
}

void LibraryFavourites::setFavourite(const std::string& key, bool favourite)
{
    if (key.empty() || isFavourite(key) == favourite) {
        return;
    }
    if (favourite) {
        m_data.favourites.push_back(key);
    } else {
        m_data.favourites.erase(std::remove(m_data.favourites.begin(), m_data.favourites.end(), key), m_data.favourites.end());
    }
    save();
    m_changed.notify();
}

std::vector<std::string> LibraryFavourites::favourites() const
{
    load();
    return m_data.favourites;
}

std::vector<std::string> LibraryFavourites::recent() const
{
    load();
    return m_data.recent;
}

void LibraryFavourites::addRecent(const std::string& key)
{
    load();
    if (!m_data.recent.empty() && m_data.recent.front() == key) {
        return;
    }
    pushRecent(m_data.recent, key);
    save();
    m_changed.notify();
}

muse::async::Notification LibraryFavourites::changed() const
{
    return m_changed;
}
