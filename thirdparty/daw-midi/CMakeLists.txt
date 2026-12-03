#
# daw/main: build the vendored MIDI libraries as static libs for au3-note-track.
# The sources in thirdparty/portsmf (tag 239) and thirdparty/portmidi (v2.0.8) are kept unmodified;
# their own CMakeLists (shared libs, install rules) are not used.
#

set(DAW_PORTSMF_DIR ${CMAKE_SOURCE_DIR}/thirdparty/portsmf)
set(DAW_PORTMIDI_DIR ${CMAKE_SOURCE_DIR}/thirdparty/portmidi)

# --- portsmf (Allegro score + Standard MIDI File read/write), MIT-style licence
add_library(portsmf STATIC
    ${DAW_PORTSMF_DIR}/src/allegro.cpp
    ${DAW_PORTSMF_DIR}/src/allegrord.cpp
    ${DAW_PORTSMF_DIR}/src/allegroserial.cpp
    ${DAW_PORTSMF_DIR}/src/allegrosmfrd.cpp
    ${DAW_PORTSMF_DIR}/src/allegrosmfwr.cpp
    ${DAW_PORTSMF_DIR}/src/allegrowr.cpp
    ${DAW_PORTSMF_DIR}/src/mfmidi.cpp
    ${DAW_PORTSMF_DIR}/src/strparse.cpp
)
target_include_directories(portsmf PUBLIC ${DAW_PORTSMF_DIR}/include)
set_target_properties(portsmf PROPERTIES UNITY_BUILD OFF POSITION_INDEPENDENT_CODE ON)
if (MSVC)
    target_compile_options(portsmf PRIVATE /W0)
    target_compile_definitions(portsmf PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(portsmf PRIVATE -w)
endif()

# --- portmidi + porttime (MIDI device I/O), MIT licence
set(DAW_PORTMIDI_SRC
    ${DAW_PORTMIDI_DIR}/pm_common/portmidi.c
    ${DAW_PORTMIDI_DIR}/pm_common/pmutil.c
    ${DAW_PORTMIDI_DIR}/porttime/porttime.c
)
if (WIN32)
    list(APPEND DAW_PORTMIDI_SRC
        ${DAW_PORTMIDI_DIR}/porttime/ptwinmm.c
        ${DAW_PORTMIDI_DIR}/pm_win/pmwin.c
        ${DAW_PORTMIDI_DIR}/pm_win/pmwinmm.c)
elseif (APPLE)
    list(APPEND DAW_PORTMIDI_SRC
        ${DAW_PORTMIDI_DIR}/porttime/ptmacosx_mach.c
        ${DAW_PORTMIDI_DIR}/pm_mac/pmmac.c
        ${DAW_PORTMIDI_DIR}/pm_mac/pmmacosxcm.c)
else()
    list(APPEND DAW_PORTMIDI_SRC
        ${DAW_PORTMIDI_DIR}/porttime/ptlinux.c
        ${DAW_PORTMIDI_DIR}/pm_linux/pmlinux.c
        ${DAW_PORTMIDI_DIR}/pm_linux/pmlinuxnull.c)
endif()

add_library(portmidi STATIC ${DAW_PORTMIDI_SRC})
add_library(portmidi::portmidi ALIAS portmidi)
target_include_directories(portmidi PUBLIC ${DAW_PORTMIDI_DIR}/pm_common ${DAW_PORTMIDI_DIR}/porttime)
set_target_properties(portmidi PROPERTIES UNITY_BUILD OFF POSITION_INDEPENDENT_CODE ON)
if (MSVC)
    target_compile_options(portmidi PRIVATE /W0)
    target_compile_definitions(portmidi PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(portmidi PRIVATE -w)
endif()
if (WIN32)
    target_link_libraries(portmidi PRIVATE winmm)
elseif (APPLE)
    target_link_libraries(portmidi PRIVATE "-framework CoreMIDI" "-framework CoreAudio" "-framework CoreFoundation" "-framework CoreServices")
else()
    find_package(Threads REQUIRED)
    target_link_libraries(portmidi PRIVATE Threads::Threads)
endif()

# --- FluidSynth 2.3.3 (LGPL-2.1), from the muse submodule's copy (unmodified, not built by muse
# here because MUSE_MODULE_AUDIO is off). Renders MIDI tracks with SoundFonts.
if (NOT TARGET fluidsynth)
    add_subdirectory(${CMAKE_SOURCE_DIR}/muse/framework/audio/thirdparty/fluidsynth daw-fluidsynth)
    set_target_properties(fluidsynth PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if (MSVC)
        target_compile_options(fluidsynth PRIVATE /W0)
    endif()
endif()
