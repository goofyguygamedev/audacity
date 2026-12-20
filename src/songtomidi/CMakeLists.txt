#
# Audacity: A Digital Audio Editor
#
# daw/main: audio to MIDI: writes down the melody, bass, chords or drums heard in an audio track (ADR-0029)
#

declare_module(songtomidi)

set(MODULE_SRC
    ${CMAKE_CURRENT_LIST_DIR}/songtomidimodule.cpp
    ${CMAKE_CURRENT_LIST_DIR}/songtomidimodule.h
    ${CMAKE_CURRENT_LIST_DIR}/songtomidicommands.h
    ${CMAKE_CURRENT_LIST_DIR}/iaudiotomidi.h
    ${CMAKE_CURRENT_LIST_DIR}/transcriptiontypes.h

    ${CMAKE_CURRENT_LIST_DIR}/internal/audiotomidi.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/audiotomidi.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/songtomidicommandscontroller.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/songtomidicommandscontroller.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/trackaudio.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/trackaudio.h

    # The listening part: plain C++, no au3 or Qt
    ${CMAKE_CURRENT_LIST_DIR}/internal/beatfinder.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/beatfinder.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/dsp.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/dsp.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/pitchmodel.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/pitchmodel.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/transcriber.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/transcriber.h
    )

set(MODULE_LINK
    muse::global
    miditrack
    )

# au3 headers and "using namespace muse" files must not share a unity batch
set(MODULE_USE_UNITY OFF)

setup_module()

# Reading the audio as it's heard
target_link_libraries(songtomidi PRIVATE
    au3wrap
    au3-clip-processing
    au3-mixer
    au3-project
    au3-track
    au3-wave-track
    )

# The note model's weights, from Spotify Basic Pitch (Apache-2.0; see share/transcription/README.md)
install(FILES ${CMAKE_SOURCE_DIR}/share/transcription/basic-pitch.weights
    ${CMAKE_SOURCE_DIR}/share/transcription/basic-pitch.license.txt
    DESTINATION ${AU4_SHARE_NAME}${AU4_INSTALL_NAME}transcription)

if (AU_BUILD_SONGTOMIDI_TESTS)
    add_subdirectory(tests)
    add_subdirectory(tools) # developer tool, to measure it on many files
endif()
