/*
* Audacity: A Digital Audio Editor
*
* daw/main: the Library panel's search, favourites and recents (ADR-0021)
*/
#pragma once

#include <memory>

#include "modularity/imodulesetup.h"

namespace au::musiclibrary {
class LibraryFavourites;

class MusicLibraryModule : public muse::modularity::IModuleSetup
{
public:
    std::string moduleName() const override;
    void registerExports() override;

private:
    std::shared_ptr<LibraryFavourites> m_favourites;
};
}
