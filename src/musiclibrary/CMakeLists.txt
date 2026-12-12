#
# Audacity: A Digital Audio Editor
#
# daw/main: the Library panel's search, favourites and recents (ADR-0021)
#

declare_module(musiclibrary)

set(MODULE_SRC
    ${CMAKE_CURRENT_LIST_DIR}/musiclibrarymodule.cpp
    ${CMAKE_CURRENT_LIST_DIR}/musiclibrarymodule.h
    ${CMAKE_CURRENT_LIST_DIR}/ilibraryfavourites.h
    ${CMAKE_CURRENT_LIST_DIR}/librarysearch.cpp
    ${CMAKE_CURRENT_LIST_DIR}/librarysearch.h
    ${CMAKE_CURRENT_LIST_DIR}/libraryuserdata.cpp
    ${CMAKE_CURRENT_LIST_DIR}/libraryuserdata.h

    ${CMAKE_CURRENT_LIST_DIR}/internal/libraryfavourites.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/libraryfavourites.h
    )

set(MODULE_LINK
    muse::global
    )

setup_module()

if (AU_BUILD_MUSICLIBRARY_TESTS)
    add_subdirectory(tests)
endif()
