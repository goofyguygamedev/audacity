/*
* Audacity: A Digital Audio Editor
*
* daw/main: transpose commands for MIDI tracks and the whole project. No other miditrack headers,
* so the app menu can include it.
*/
#pragma once

#include <string>

#include "framework/rcommand/commandtypes.h"

namespace au::miditrack {
//! Track menu: move a MIDI track's notes (params: trackId, semitones; ±12 = an octave)
inline static const muse::rcommand::Command MIDITRACK_TRANSPOSE_COMMAND("command://miditrack/transpose");
inline static const std::string MIDITRACK_SEMITONES_PARAM("semitones");

//! Tracks menu: the whole project. Octaves move the MIDI tracks that follow the project key;
//! semitones change the project key (everything that follows it moves along).
inline static const muse::rcommand::Command MIDITRACK_PROJECT_OCTAVE_UP_COMMAND("command://miditrack/project-octave-up");
inline static const muse::rcommand::Command MIDITRACK_PROJECT_OCTAVE_DOWN_COMMAND("command://miditrack/project-octave-down");
inline static const muse::rcommand::Command MIDITRACK_PROJECT_SEMITONE_UP_COMMAND("command://miditrack/project-semitone-up");
inline static const muse::rcommand::Command MIDITRACK_PROJECT_SEMITONE_DOWN_COMMAND("command://miditrack/project-semitone-down");
}
