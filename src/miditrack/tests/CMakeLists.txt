#
# Audacity: A Digital Audio Editor
#

set(MODULE_TEST miditrack_tests)

set(MODULE_TEST_SRC
    ${CMAKE_CURRENT_LIST_DIR}/midiinputtypes_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midilibrarytypes_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/notetracksynth_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midilivemonitor_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midiregion_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/builtinpatterns_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midieffects_tests.cpp
    )

set(MODULE_TEST_LINK
    miditrack
    au3-note-track
    au3-realtime-effects
    au3-components
    au3-xml
    portsmf
    wxBase
    )

include(SetupGTest)

# daw/main: the downloaded SoundFonts (gitignored); the synth tests skip when they're missing
target_compile_definitions(miditrack_tests PRIVATE DAW_TEST_SOUNDFONT_DIR="${CMAKE_SOURCE_DIR}/.ai/soundfonts"
    DAW_TEST_PATTERN_DIR="${CMAKE_SOURCE_DIR}/share/patterns")
