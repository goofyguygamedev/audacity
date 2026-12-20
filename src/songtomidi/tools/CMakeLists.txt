# daw/main: developer tool: audio to MIDI from the command line
add_executable(songtomidi_transcribe ${CMAKE_CURRENT_LIST_DIR}/transcribe.cpp)
target_link_libraries(songtomidi_transcribe PRIVATE songtomidi)
