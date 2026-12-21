/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI commands (ADR-0030). No other voicemidi headers, so menus can include it.
*/
#pragma once

#include "framework/rcommand/commandtypes.h"

namespace au::voicemidi {
//! Opens (or raises) the Voice settings window
inline static const muse::rcommand::Command VOICEMIDI_SETTINGS_COMMAND("command://voicemidi/settings");
//! The window itself is registered by projectscene
inline static const char* VOICEMIDI_SETTINGS_URI = "audacity://projectscene/voicesettings";
}
