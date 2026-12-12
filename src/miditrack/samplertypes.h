/*
* Audacity: A Digital Audio Editor
*
* daw/main: "Make MIDI instrument from audio": the settings of a sampled instrument and the
* categories it can be saved in. Pure C++, unit-tested.
*
* A sampled instrument is a small SoundFont (.sf2) made from part of an audio track, saved in
* <user data>/Sampled Instruments/<category>/<name>.sf2. Because it's an ordinary SoundFont,
* playback, live keyboard monitoring and both exports need nothing special for it.
*/
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "midilibrarytypes.h"

namespace au::miditrack {
//! How the keys of a MIDI keyboard play the sampled sound
enum class SampleMode {
    //! The whole sound on every key, pitched up or down from the root note (a classic sampler)
    Pitched = 0,
    //! The sound cut into slices, one per key from `firstKey` up, each at its original pitch
    Sliced,
};

//! Where the slices of a sliced instrument start
enum class SliceMethod {
    EqualParts = 0, //!< `sliceCount` slices of the same length
    BeatGrid,       //!< every `gridBeats` quarter notes at the project tempo
    Transients,     //!< at the attacks (drum hits, plucked notes), `sensitivity` 0..1
};

//! Where a slice stops
enum class SliceEnd {
    NextSlice = 0, //!< at the start of the next slice (chopped)
    EndOfSound,    //!< plays on to the end of the sampled range: keys start the sound at different points
};

struct SampleInstrumentSettings {
    std::string name;
    std::string category; //!< the folder: a premade category (see sampleCategoryFolders) or a custom name

    SampleMode mode = SampleMode::Pitched;

    // Pitched
    int rootKey = 60;         //!< the key that plays the sound at its own pitch (60 = C4); -1 = detect
    bool loop = false;        //!< hold a key to keep the sound going: loops from `loopStart` to the end
    double loopStart = 0.5;   //!< 0..1 of the sound

    // Sliced
    SliceMethod sliceMethod = SliceMethod::EqualParts;
    int sliceCount = 16;
    double gridBeats = 1.0;   //!< slice length in quarter notes for BeatGrid
    double tempo = 120.0;     //!< quarter notes per minute, for BeatGrid
    double sensitivity = 0.5; //!< for Transients
    int firstKey = 36;        //!< the key of the first slice (36 = C2, the usual first drum pad)
    SliceEnd sliceEnd = SliceEnd::NextSlice;
    bool oneShot = true;      //!< a slice plays to its end even when the key is let go

    // Both
    double releaseSeconds = 0.15; //!< fade after the key is let go (not for one-shot slices)
    bool normalize = true;        //!< peak at -1 dB
    double gainDb = 0.0;          //!< volume change after normalizing, MIN_GAIN_DB..MAX_GAIN_DB
    bool stereo = true;           //!< keep both channels of a stereo track (else mixed to mono)
};

constexpr double MIN_GAIN_DB = -24.0;
constexpr double MAX_GAIN_DB = 24.0;
constexpr int MIN_SLICES = 1;
constexpr int MAX_SLICES = 128;
//! Longest range that can be sampled, so instruments stay small enough to load quickly
constexpr double MAX_SAMPLE_SECONDS = 120.0;

//! The premade categories: the General MIDI families of the instrument picker, as folder names.
//! A sample saved in one of these shows up in that family's submenu of the instrument picker.
inline const std::vector<std::string>& sampleCategoryFolders()
{
    static const std::vector<std::string> folders {
        "Piano", "Chromatic Percussion", "Organ", "Guitar", "Bass", "Strings", "Ensemble", "Brass",
        "Reed", "Pipe", "Synth Lead", "Synth Pad", "Synth Effects", "Ethnic", "Percussive",
        "Sound Effects", "Drum Kits",
    };
    return folders;
}

inline std::string sampleCategoryFolder(InstrumentFamily family)
{
    return sampleCategoryFolders().at(static_cast<size_t>(family));
}

//! The family a sample folder stands for, if it's a premade category (case-insensitive)
inline std::optional<InstrumentFamily> familyForSampleFolder(const std::string& folder)
{
    const auto& folders = sampleCategoryFolders();
    for (size_t i = 0; i < folders.size(); ++i) {
        if (toLower(folders[i]) == toLower(folder)) {
            return static_cast<InstrumentFamily>(i);
        }
    }
    return std::nullopt;
}

//! A name usable as a file or folder name on every system: no path separators or reserved
//! characters, no leading/trailing dots or spaces, at most 64 characters; `fallback` if nothing is left
inline std::string safeFileName(const std::string& name, const std::string& fallback)
{
    std::string out;
    for (const char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 32 || std::string("<>:\"/\\|?*").find(c) != std::string::npos) {
            out += ' ';
        } else {
            out += c;
        }
    }
    const auto first = out.find_first_not_of(" .");
    const auto last = out.find_last_not_of(" .");
    out = first == std::string::npos ? std::string() : out.substr(first, last - first + 1);
    if (out.size() > 64) {
        out.resize(64);
        // Don't cut a UTF-8 sequence in half
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) {
            out.pop_back();
        }
        if (!out.empty() && (static_cast<unsigned char>(out.back()) & 0x80)) {
            out.pop_back();
        }
    }
    static const std::vector<std::string> reserved { "con", "prn", "aux", "nul", "com1", "com2", "com3", "com4",
                                                     "lpt1", "lpt2", "lpt3" };
    for (const std::string& r : reserved) {
        if (toLower(out) == r) {
            out += "_";
        }
    }
    return out.empty() ? fallback : out;
}

//! A sampled instrument in the library
struct SampledInstrument {
    std::string category; //!< its folder
    std::string name;     //!< from the file name
    std::string path;     //!< absolute UTF-8 path of the .sf2
    bool editable = false; //!< its source audio and settings were saved with it, so it can be re-made
};

//! The files of a sampled instrument: the SoundFont, plus what it was made from (for editing)
struct SampledInstrumentFiles {
    std::vector<uint8_t> sf2;
    std::vector<uint8_t> sourceWav;  //!< "<name>.sample.wav"; empty = not saved
    std::string settingsJson;        //!< "<name>.sample.json"
};

//! "C4" for 60 (MIDI note numbers, 60 = middle C = C4)
inline std::string midiNoteName(int key)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (key < 0 || key > 127) {
        return std::string();
    }
    return std::string(names[key % 12]) + std::to_string(key / 12 - 1);
}
}
