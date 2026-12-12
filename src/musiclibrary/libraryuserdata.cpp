/*
* Audacity: A Digital Audio Editor
*
* daw/main: the favourites file of the Library panel (ADR-0021)
*/
#include "libraryuserdata.h"

#include <algorithm>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace au::musiclibrary {
namespace {
std::vector<std::string> readList(const QJsonValue& value, size_t max)
{
    std::vector<std::string> list;
    for (const QJsonValue& v : value.toArray()) {
        const std::string key = v.toString().toStdString();
        if (!key.empty() && std::find(list.begin(), list.end(), key) == list.end()) {
            list.push_back(key);
            if (list.size() >= max) {
                break;
            }
        }
    }
    return list;
}

QJsonArray writeList(const std::vector<std::string>& list)
{
    QJsonArray array;
    for (const std::string& key : list) {
        array.append(QString::fromStdString(key));
    }
    return array;
}
}

LibraryUserData parseLibraryUserData(const QByteArray& json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject() || doc.object().value("version").toInt() != 1) {
        return {};
    }
    const QJsonObject root = doc.object();
    LibraryUserData data;
    data.favourites = readList(root.value("favourites"), 100000);
    data.recent = readList(root.value("recent"), MAX_RECENT);
    return data;
}

QByteArray serializeLibraryUserData(const LibraryUserData& data)
{
    QJsonObject root;
    root["version"] = 1;
    root["favourites"] = writeList(data.favourites);
    root["recent"] = writeList(data.recent);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

void pushRecent(std::vector<std::string>& recent, const std::string& key, size_t max)
{
    if (key.empty()) {
        return;
    }
    recent.erase(std::remove(recent.begin(), recent.end(), key), recent.end());
    recent.insert(recent.begin(), key);
    if (recent.size() > max) {
        recent.resize(max);
    }
}
}
