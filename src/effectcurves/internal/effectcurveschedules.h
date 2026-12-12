/*
* Audacity: A Digital Audio Editor
*
* daw/main: effect curves (ADR-0015). Turns the curves of a track's clips and MIDI boxes into the
* schedules its curve-driven effects follow during playback and export.
*/
#pragma once

#include <cstdint>
#include <map>

#include "au3-realtime-effects/EffectCurveSchedule.h"

class Track;

namespace au::effectcurves {
//! How many amounts a table over `seconds` gets (about 5 ms apart, within limits)
size_t tableSizeFor(double seconds);

//! The schedule of each curve id, from the clips of a wave track or the boxes of a note track
std::map<uint64_t, EffectCurveSchedule> buildSchedules(const Track& track);

//! Gives every curve-driven effect in the track's effect stack its schedule (none: dry everywhere)
void applySchedules(Track& track);
}
