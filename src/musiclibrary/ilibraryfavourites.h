/*
* Audacity: A Digital Audio Editor
*
* daw/main: favourite and recently used Library items (ADR-0021)
*/
#pragma once

#include <string>
#include <vector>

#include "framework/global/async/notification.h"
#include "framework/global/modularity/imoduleinterface.h"

namespace au::musiclibrary {
//! Favourites and recents, kept in the user's data folder (library-favourites.json); keys from libraryKey()
class ILibraryFavourites : MODULE_GLOBAL_INTERFACE
{
    INTERFACE_ID(ILibraryFavourites)

public:
    virtual ~ILibraryFavourites() = default;

    virtual bool isFavourite(const std::string& key) const = 0;
    virtual void setFavourite(const std::string& key, bool favourite) = 0;
    virtual std::vector<std::string> favourites() const = 0;

    //! Most recent first
    virtual std::vector<std::string> recent() const = 0;
    virtual void addRecent(const std::string& key) = 0;

    virtual muse::async::Notification changed() const = 0;
};
}
