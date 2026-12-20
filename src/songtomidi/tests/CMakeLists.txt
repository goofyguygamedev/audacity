#
# Audacity: A Digital Audio Editor
#
# daw/main: audio to MIDI
#

set(MODULE_TEST songtomidi_tests)

set(MODULE_TEST_SRC
    ${CMAKE_CURRENT_LIST_DIR}/environment.cpp
    ${CMAKE_CURRENT_LIST_DIR}/transcriber_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/trackaudio_tests.cpp
    # au3-clip-processing's in-memory sample storage for tests
    ${CMAKE_SOURCE_DIR}/au3/libraries/au3-clip-processing/tests/MockSampleBlockFactory.cpp
    ${CMAKE_SOURCE_DIR}/au3/libraries/au3-clip-processing/tests/MockSampleBlock.cpp
    )

set(MODULE_TEST_LINK
    songtomidi
    au3wrap
    au3-clip-processing
    au3-mixer
    au3-project
    au3-project-rate
    au3-track
    au3-wave-track
    wxBase
    )

include(SetupGTest)

target_compile_definitions(songtomidi_tests PRIVATE DAW_TEST_TRANSCRIPTION_DIR="${CMAKE_SOURCE_DIR}/share/transcription")
target_include_directories(songtomidi_tests PRIVATE ${CMAKE_SOURCE_DIR}/au3/libraries/au3-clip-processing/tests)
