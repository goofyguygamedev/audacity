/*
* Audacity: A Digital Audio Editor
*
* daw/main: the Library panel's search, favourites and recents (ADR-0021)
*/
#include "musiclibrarymodule.h"

#include "framework/global/modularity/ioc.h"

#include "internal/libraryfavourites.h"

using namespace au::musiclibrary;
using namespace muse::modularity;

static const std::string mname("musiclibrary");

std::string MusicLibraryModule::moduleName() const
{
    return mname;
}

void MusicLibraryModule::registerExports()
{
    m_favourites = std::make_shared<LibraryFavourites>();
    globalIoc()->registerExport<ILibraryFavourites>(mname, m_favourites);
}
