#
# Audacity: A Digital Audio Editor
#
# daw/main: optional sound packs, downloaded only when the user picks them (ADR-0022)
#

declare_module(soundpacks)

set(MODULE_SRC
    ${CMAKE_CURRENT_LIST_DIR}/soundpacksmodule.cpp
    ${CMAKE_CURRENT_LIST_DIR}/soundpacksmodule.h
    ${CMAKE_CURRENT_LIST_DIR}/isoundpacks.h
    ${CMAKE_CURRENT_LIST_DIR}/soundpackstypes.cpp
    ${CMAKE_CURRENT_LIST_DIR}/soundpackstypes.h
    ${CMAKE_CURRENT_LIST_DIR}/soundpackscommands.h

    ${CMAKE_CURRENT_LIST_DIR}/internal/soundpacksservice.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/soundpacksservice.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/soundpackscommandscontroller.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/soundpackscommandscontroller.h
    )

set(MODULE_LINK
    muse::global
    muse::network
    miditrack
    )

setup_module()

# The list of packs (no sounds: those are downloaded by the user, if they want them)
install(FILES ${CMAKE_SOURCE_DIR}/share/soundpacks/catalog.json
    DESTINATION ${AU4_SHARE_NAME}${AU4_INSTALL_NAME}soundpacks)

if (AU_BUILD_SOUNDPACKS_TESTS)
    add_subdirectory(tests)
endif()
