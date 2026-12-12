/*
* Audacity: A Digital Audio Editor
*
* daw/main: opens the optional Sound packs window (ADR-0022)
*/
#pragma once

#include "framework/rcommand/commandtypes.h"

namespace au::soundpacks {
inline static const muse::rcommand::Command SOUND_PACKS_OPEN_COMMAND("command://soundpacks/open");
//! The window itself is registered by projectscene
inline static const char* SOUND_PACKS_URI = "audacity://projectscene/soundpacks";
}
