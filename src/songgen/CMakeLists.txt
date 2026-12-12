#
# Audacity: A Digital Audio Editor
#
# daw/main: random song generator: a "Create random song" panel and a true random song command (ADR-0023)
#

declare_module(songgen)

set(MODULE_SRC
    ${CMAKE_CURRENT_LIST_DIR}/songgenmodule.cpp
    ${CMAKE_CURRENT_LIST_DIR}/songgenmodule.h
    ${CMAKE_CURRENT_LIST_DIR}/isonggenerator.h
    ${CMAKE_CURRENT_LIST_DIR}/songgencommands.h
    ${CMAKE_CURRENT_LIST_DIR}/songgentypes.cpp
    ${CMAKE_CURRENT_LIST_DIR}/songgentypes.h
    ${CMAKE_CURRENT_LIST_DIR}/songplanner.cpp
    ${CMAKE_CURRENT_LIST_DIR}/songplanner.h

    ${CMAKE_CURRENT_LIST_DIR}/internal/songgenerator.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/songgenerator.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/songgencommandscontroller.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/songgencommandscontroller.h
    )

set(MODULE_LINK
    muse::global
    miditrack
    )

# au3 headers and "using namespace muse" files must not share a unity batch
set(MODULE_USE_UNITY OFF)

setup_module()

# The section labels are an au3 label track
target_link_libraries(songgen PRIVATE
    au3wrap
    au3-label-track
    au3-project
    au3-track
    au3-time-frequency-selection
    )

if (AU_BUILD_SONGGEN_TESTS)
    add_subdirectory(tests)
endif()
