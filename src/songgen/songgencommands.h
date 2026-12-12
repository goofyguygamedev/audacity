/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song commands (Tracks menu, project toolbar, add-track popup). No other songgen
* headers, so menus can include it.
*/
#pragma once

#include "framework/rcommand/commandtypes.h"

namespace au::songgen {
//! Opens the "Create random song" panel
inline static const muse::rcommand::Command SONGGEN_OPEN_COMMAND("command://songgen/open");
//! Makes a song with every option picked at random, at once
inline static const muse::rcommand::Command SONGGEN_TRUE_RANDOM_COMMAND("command://songgen/true-random");
//! The panel itself is registered by projectscene
inline static const char* SONGGEN_URI = "audacity://projectscene/randomsong";
}
