#
# Audacity: A Digital Audio Editor
#
# daw/main: random song generator
#

set(MODULE_TEST songgen_tests)

set(MODULE_TEST_SRC
    ${CMAKE_CURRENT_LIST_DIR}/songplanner_tests.cpp
    )

set(MODULE_TEST_LINK
    songgen
    miditrack
    au3-clip-processing # miditrack headers use its fade curves
    )

include(SetupGTest)

target_compile_definitions(songgen_tests PRIVATE DAW_TEST_PATTERN_DIR="${CMAKE_SOURCE_DIR}/share/patterns")
