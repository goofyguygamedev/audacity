#
# Audacity: A Digital Audio Editor
#
# daw/main: effect curves on audio clips and MIDI loop boxes (ADR-0015)
#

declare_module(effectcurves)

set(MODULE_SRC
    ${CMAKE_CURRENT_LIST_DIR}/effectcurvesmodule.cpp
    ${CMAKE_CURRENT_LIST_DIR}/effectcurvesmodule.h
    ${CMAKE_CURRENT_LIST_DIR}/ieffectcurves.h

    ${CMAKE_CURRENT_LIST_DIR}/internal/au3effectcurves.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/au3effectcurves.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/effectcurveschedules.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/effectcurveschedules.h
    )

set(MODULE_LINK
    muse::global
    )

# au3 headers and "using namespace muse" files must not share a unity batch
set(MODULE_USE_UNITY OFF)

setup_module()

target_link_libraries(effectcurves PRIVATE
    au3wrap
    au3-clip-processing
    au3-note-track
    au3-project
    au3-realtime-effects
    au3-track
    au3-wave-track
    )

if (AU_BUILD_EFFECTCURVES_TESTS)
    add_subdirectory(tests)
endif()
