/*
* Audacity: A Digital Audio Editor
*
* daw/main: MIDI track commands.
*/
#pragma once

#include <string>

#include "framework/rcommand/commandtypes.h"

namespace au::miditrack {
inline static const muse::rcommand::Command MIDITRACK_NEW_MIDI_TRACK_COMMAND("command://miditrack/new-midi-track");
//! Track menu: lock a track against following the project key (checkable; param: trackId).
//! (A MIDI track's tempo is linked/unlinked with the chain button in its header instead.)
inline static const muse::rcommand::Command MIDITRACK_TOGGLE_KEY_LOCK_COMMAND("command://miditrack/toggle-key-lock");
inline static const std::string MIDITRACK_TRACK_ID_PARAM("trackId");
//! Start or stop a MIDI-only take (Record, when only MIDI tracks are armed)
inline static const muse::rcommand::Command MIDITRACK_RECORD_TAKE_COMMAND("command://miditrack/record-take");
}
