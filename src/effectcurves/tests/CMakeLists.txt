#
# Audacity: A Digital Audio Editor
#
# daw/main: effect curves
#

set(MODULE_TEST effectcurves_tests)

set(MODULE_TEST_SRC
    ${CMAKE_CURRENT_LIST_DIR}/effectcurves_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../internal/effectcurveschedules.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../internal/effectcurveschedules.h
    )

set(MODULE_TEST_LINK
    au3-clip-processing
    au3-components
    au3-effects
    au3-note-track
    au3-realtime-effects
    au3-track
    au3-wave-track
    au3-xml
    wxBase
    )

include(SetupGTest)
