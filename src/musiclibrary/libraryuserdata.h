/*
* Audacity: A Digital Audio Editor
*
* daw/main: the favourites file of the Library panel (ADR-0021)
*/
#pragma once

#include <string>
#include <vector>

#include <QByteArray>

namespace au::musiclibrary {
struct LibraryUserData {
    std::vector<std::string> favourites; //!< in the order they were starred
    std::vector<std::string> recent;     //!< most recent first
};

constexpr size_t MAX_RECENT = 50;

//! {"version": 1, "favourites": [...], "recent": [...]}; anything else (or junk) gives empty lists
LibraryUserData parseLibraryUserData(const QByteArray& json);
QByteArray serializeLibraryUserData(const LibraryUserData& data);

//! Moves (or adds) key to the front, keeping at most max entries
void pushRecent(std::vector<std::string>& recent, const std::string& key, size_t max = MAX_RECENT);
}
