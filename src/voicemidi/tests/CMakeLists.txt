#
# Audacity: A Digital Audio Editor
#
# daw/main: voice to MIDI, live
#

set(MODULE_TEST voicemidi_tests)

set(MODULE_TEST_SRC
    ${CMAKE_CURRENT_LIST_DIR}/voicetracker_tests.cpp
    )

set(MODULE_TEST_LINK
    voicemidi
    )

include(SetupGTest)
