/*
* Audacity: A Digital Audio Editor
*
* daw/main: favourite and recently used Library items (ADR-0021)
*/
#pragma once

#include "framework/global/iglobalconfiguration.h"
#include "framework/global/modularity/ioc.h"

#include "../ilibraryfavourites.h"
#include "../libraryuserdata.h"

namespace au::musiclibrary {
class LibraryFavourites : public ILibraryFavourites
{
    muse::GlobalInject<muse::IGlobalConfiguration> globalConfiguration;

public:
    bool isFavourite(const std::string& key) const override;
    void setFavourite(const std::string& key, bool favourite) override;
    std::vector<std::string> favourites() const override;

    std::vector<std::string> recent() const override;
    void addRecent(const std::string& key) override;

    muse::async::Notification changed() const override;

private:
    void load() const;
    void save();
    QString filePath() const;

    mutable bool m_loaded = false;
    mutable LibraryUserData m_data;
    muse::async::Notification m_changed;
};
}
