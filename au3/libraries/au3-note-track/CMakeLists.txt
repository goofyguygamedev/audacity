#[[
A track that holds MIDI data.  Playback of MIDI.
]]

set( TARGET au3-note-track )

set( SOURCES
   DawVorbisDecoder.cpp
   MIDIPlay.cpp
   MIDIPlay.h
   MidiLoopRegions.cpp
   MidiLoopRegions.h
   MidiTrackSound.cpp
   MidiTrackSound.h
   NoteTrack.cpp
   NoteTrack.h
   NoteTrackSynth.cpp
   LiveEffectChain.cpp # daw/main
   LiveEffectChain.h
   TrackMusicLocks.cpp
   TrackMusicLocks.h
   NoteTrackSynth.h
   WrapAllegro.h
)
set( LIBRARIES
PUBLIC
   au3-audio-io
   au3-clip-processing # daw/main: FadeSpline (loop box fades)
   au3-mixer
   au3-playable-track
   au3-preferences
   au3-utility
PRIVATE
   au3-audio-devices
   au3-basic-ui
   au3-exceptions
   au3-project
   au3-realtime-effects # daw/main: NoteTrack saves its realtime effect stack
   au3-strings
   au3-track
   portmidi::portmidi
   portaudio::portaudio # daw/main: MIDIPlay.cpp includes portaudio.h
   portsmf
   fluidsynth # daw/main: MIDI track sound (NoteTrackSynth)
   wxBase
)
audacity_library( ${TARGET} "${SOURCES}" "${LIBRARIES}"
   "" ""
)

# daw/main: NoteTrack.h/.cpp are compiled only with USE_MIDI; dependents need it too
target_compile_definitions(${TARGET} PUBLIC USE_MIDI)

# daw/main: stb_vorbis (for .sf3 SoundFonts) and FluidSynth's vorbis hook header live in the muse tree
target_include_directories(${TARGET} PRIVATE
   ${CMAKE_SOURCE_DIR}/muse/framework/audio
   ${CMAKE_SOURCE_DIR}/muse/framework/audio/thirdparty/fluidsynth
)
set_source_files_properties(DawVorbisDecoder.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON SKIP_PRECOMPILE_HEADERS ON)
