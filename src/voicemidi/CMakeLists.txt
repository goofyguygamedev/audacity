#
# Audacity: A Digital Audio Editor
#
# daw/main: voice to MIDI, live: hum or sing and the highlighted MIDI track plays the tune (ADR-0030)
#

declare_module(voicemidi)

set(MODULE_SRC
    ${CMAKE_CURRENT_LIST_DIR}/voicemidimodule.cpp
    ${CMAKE_CURRENT_LIST_DIR}/voicemidimodule.h
    ${CMAKE_CURRENT_LIST_DIR}/ivoicemidi.h
    ${CMAKE_CURRENT_LIST_DIR}/voicemidicommands.h

    # The listening part: plain C++, no au3 or Qt
    ${CMAKE_CURRENT_LIST_DIR}/voicetracker.cpp
    ${CMAKE_CURRENT_LIST_DIR}/voicetracker.h

    ${CMAKE_CURRENT_LIST_DIR}/internal/voiceinput.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/voiceinput.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/voicemidicontroller.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/voicemidicontroller.h
    ${CMAKE_CURRENT_LIST_DIR}/internal/voicemidicommandscontroller.cpp
    ${CMAKE_CURRENT_LIST_DIR}/internal/voicemidicommandscontroller.h
    )

set(MODULE_LINK
    muse::global
    miditrack
    playback
    record
    )

# au3 headers and "using namespace muse" files must not share a unity batch
set(MODULE_USE_UNITY OFF)

setup_module()

# The microphone stream and the live synth
target_link_libraries(voicemidi PRIVATE
    au3-audio-devices
    au3-note-track
    portaudio::portaudio
    wxBase
    )

if (AU_BUILD_VOICEMIDI_TESTS)
    add_subdirectory(tests)
endif()
