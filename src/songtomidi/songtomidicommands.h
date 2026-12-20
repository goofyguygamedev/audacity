/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI commands (audio track and clip menus). No other songtomidi headers, so menus
* can include it.
*/
#pragma once

#include "framework/rcommand/commandtypes.h"

namespace au::songtomidi {
//! Opens the "Convert to MIDI" dialog for an audio track, or one of its clips
inline static const muse::rcommand::Command SONGTOMIDI_CONVERT_COMMAND("command://songtomidi/convert");
inline static const char* SONGTOMIDI_TRACK_ID_PARAM = "trackId";
inline static const char* SONGTOMIDI_START_PARAM = "start"; //!< optional: a clip's range in seconds
inline static const char* SONGTOMIDI_END_PARAM = "end";
//! The dialog itself is registered by projectscene
inline static const char* SONGTOMIDI_CONVERT_URI = "audacity://projectscene/converttomidi";
}
