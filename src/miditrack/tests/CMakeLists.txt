#
# Audacity: A Digital Audio Editor
#

set(MODULE_TEST miditrack_tests)

set(MODULE_TEST_SRC
    ${CMAKE_CURRENT_LIST_DIR}/environment.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midiinputtypes_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midilibrarytypes_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/notetracksynth_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midilivemonitor_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midiregion_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midiexport_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/gamemusicexport_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/gamemusicbake_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midieffects_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/midiregionnames_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/miditracksound_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/builtinpatterns_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/patterntags_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/sampleinstrument_tests.cpp
    # AU3 projects need a sample block factory: reuse au3-clip-processing's in-memory test one
    ${CMAKE_SOURCE_DIR}/au3/libraries/au3-clip-processing/tests/MockSampleBlockFactory.cpp
    ${CMAKE_SOURCE_DIR}/au3/libraries/au3-clip-processing/tests/MockSampleBlock.cpp
    )

set(MODULE_TEST_LINK
    miditrack
    au3wrap
    au3-note-track
    au3-import-export
    au3-project
    au3-wave-track
    au3-mixer
    au3-numeric-formats
    au3-time-frequency-selection
    fluidsynth # the game music tests play the exported .mid with FluidSynth's file player
    au3-realtime-effects
    au3-components
    au3-xml
    portsmf
    wxBase
    )

include(SetupGTest)

# daw/main: the downloaded SoundFonts (gitignored); the synth tests skip when they're missing
target_compile_definitions(miditrack_tests PRIVATE DAW_TEST_SOUNDFONT_DIR="${CMAKE_SOURCE_DIR}/.ai/soundfonts"
    DAW_TEST_SOUNDPACK_DIR="${CMAKE_SOURCE_DIR}/.ai/soundpacks-out" # built optional packs (ADR-0022)
    DAW_TEST_BUILTIN_SOUNDFONT_DIR="${CMAKE_SOURCE_DIR}/share/soundfonts" # shipped synth drum kits (ADR-0025)
    DAW_TEST_PATTERN_DIR="${CMAKE_SOURCE_DIR}/share/patterns")
target_include_directories(miditrack_tests PRIVATE ${CMAKE_SOURCE_DIR}/au3/libraries/au3-clip-processing/tests)
