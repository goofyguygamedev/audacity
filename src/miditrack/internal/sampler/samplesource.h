/*
* Audacity: A Digital Audio Editor
*
* daw/main: what a sampled instrument was made from, saved next to its .sf2 so it can be edited
* later: the audio (a 32-bit float WAV, "<name>.sample.wav") and the settings ("<name>.sample.json").
*/
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "miditrack/samplertypes.h"
#include "sampleinstrumentbuilder.h"

namespace au::miditrack::sampler {
//! A RIFF/WAVE file with 32-bit float samples (interleaved when stereo)
std::vector<uint8_t> encodeWav(const SampleAudio& audio);
//! Reads PCM 16/24/32-bit or float 32-bit WAV, 1 or 2 channels; empty audio if it can't
SampleAudio decodeWav(const std::vector<uint8_t>& bytes);

std::string settingsToJson(const SampleInstrumentSettings& settings);
std::optional<SampleInstrumentSettings> settingsFromJson(const std::string& json);
}
