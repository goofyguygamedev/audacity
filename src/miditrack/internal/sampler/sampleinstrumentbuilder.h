/*
* Audacity: A Digital Audio Editor
*
* daw/main: turns a piece of audio into a SoundFont 2 instrument ("Make MIDI instrument from
* audio" in an audio track's menu). Pitched: one sample on every key, pitched from its root
* note, optionally looped. Sliced: the audio cut into slices (equal parts, a beat grid or at the
* transients), one per key, each at its own pitch. Pure C++: no Qt, no AU3.
*/
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "miditrack/samplertypes.h"

namespace au::miditrack::sampler {
struct SampleAudio {
    double rate = 44100.0;
    std::vector<std::vector<float> > channels; //!< 1 or 2, all the same length

    size_t frames() const { return channels.empty() ? 0 : channels.front().size(); }
    double seconds() const { return rate > 0 ? static_cast<double>(frames()) / rate : 0.0; }
};

std::vector<float> mixToMono(const SampleAudio& audio);

//! Mono unless `settings.stereo` and the audio is stereo; peak at -1 dB if `settings.normalize`
SampleAudio prepareAudio(const SampleAudio& audio, const SampleInstrumentSettings& settings);
//! The loudest sample in dBFS (-200 for silence)
double peakDb(const SampleAudio& audio);

//! Frames where the attacks are; the first is 0 unless there is only silence before the first attack; `sensitivity` 0..1 (more = more onsets)
std::vector<size_t> detectTransients(const std::vector<float>& mono, double rate, double sensitivity);

//! The pitch of the sound's steadiest loud part, in Hz; nothing if it has no clear pitch
std::optional<double> detectPitch(const std::vector<float>& mono, double rate);

//! The nearest MIDI key (69 = A4 = 440 Hz), clamped to 0..127
int frequencyToKey(double hz);

//! The frames where the slices start (the first is 0), for a sliced instrument; at most as many
//! as there are keys from `firstKey` up and MAX_SLICES
std::vector<size_t> sliceStarts(const SampleAudio& audio, const SampleInstrumentSettings& settings);

struct BuildResult {
    std::vector<uint8_t> sf2;  //!< empty on failure
    std::string error;
    int rootKey = 60;          //!< pitched: the root key used (detected or chosen)
    bool rootDetected = false; //!< pitched: `rootKey` came from pitch detection
    std::vector<size_t> slices; //!< sliced: slice start frames
};

//! The instrument as an SF2 file: one preset, bank 0 program 0, named after `settings.name`
BuildResult buildInstrument(const SampleAudio& audio, const SampleInstrumentSettings& settings);

//! The root key `buildInstrument` would use: `settings.rootKey`, or the detected pitch (60 if none)
int chooseRootKey(const SampleAudio& audio, const SampleInstrumentSettings& settings, bool* detected = nullptr);
}
