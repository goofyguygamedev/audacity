/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI (ADR-0029): audio of one part -> notes. Pure C++, safe on any thread
*/
#pragma once

#include <vector>

#include "../transcriptiontypes.h"
#include "pitchmodel.h"

namespace au::songtomidi {
//! `audio`: mono. Drums don't need the model
Transcription transcribe(const std::vector<float>& audio, double rate, const TranscribeSettings& settings, const PitchModel& model,
                         const TranscribeProgress& progress = {});
}
