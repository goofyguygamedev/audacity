/*
* Audacity: A Digital Audio Editor
*
* daw/main: pure helpers for the SoundFont and pattern libraries (unit-tested).
*/
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace au::miditrack {
struct SoundFontFile {
    std::string name; //!< file name, e.g. "GeneralUser-GS.sf2"; what projects store for library SoundFonts
    std::string path; //!< absolute UTF-8 path
};

struct MidiPattern {
    std::string category; //!< genre: the first sub-folder, e.g. "House & EDM"
    std::string kind;     //!< the second sub-folder, e.g. "Drums" or "Bass"; empty if there is none
    std::string name;     //!< display name, from the file name
    std::string path;     //!< absolute UTF-8 path of the .mid file
};

struct SoundFontInstrument {
    int bank = 0;    //!< 128 = drum kits
    int program = 0;
    std::string name;
};

inline std::string toLower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

inline bool isSoundFontFileName(const std::string& fileName)
{
    const std::string lower = toLower(fileName);
    auto endsWith = [&](const char* ext) {
        const std::string e(ext);
        return lower.size() > e.size() && lower.compare(lower.size() - e.size(), e.size(), e) == 0;
    };
    return endsWith(".sf2") || endsWith(".sf3");
}

//! The bundled SoundFonts, best general-purpose choice first
inline const std::vector<std::string>& preferredDefaultSoundFonts()
{
    static const std::vector<std::string> names {
        "GeneralUser-GS.sf2", "MuseScore_General.sf3", "FluidR3_GM.sf2", "TimGM6mb.sf2"
    };
    return names;
}

//! The chosen default if it is available, else the first preferred one found, else the first SoundFont
inline std::string chooseDefaultSoundFont(const std::vector<SoundFontFile>& available, const std::string& chosen)
{
    auto find = [&](const std::string& name) {
        return std::find_if(available.begin(), available.end(), [&](const SoundFontFile& f) {
            return toLower(f.name) == toLower(name) || f.path == name;
        });
    };
    if (!chosen.empty()) {
        if (auto it = find(chosen); it != available.end()) {
            return it->path;
        }
    }
    for (const std::string& name : preferredDefaultSoundFonts()) {
        if (auto it = find(name); it != available.end()) {
            return it->path;
        }
    }
    return available.empty() ? std::string() : available.front().path;
}

//! A track's stored SoundFont: empty = the default; a library file name; or an absolute path
inline std::string resolveSoundFont(const std::vector<SoundFontFile>& available, const std::string& stored,
                                    const std::string& defaultPath)
{
    if (stored.empty()) {
        return defaultPath;
    }
    for (const SoundFontFile& f : available) {
        if (toLower(f.name) == toLower(stored) || f.path == stored) {
            return f.path;
        }
    }
    return stored; // an absolute path to a file outside the library (may be missing)
}

//! "02-funk-groove.mid" -> "Funk groove"
inline std::string patternDisplayName(std::string fileName)
{
    const auto dot = fileName.find_last_of('.');
    if (dot != std::string::npos) {
        fileName.erase(dot);
    }
    size_t i = 0;
    while (i < fileName.size() && (std::isdigit(static_cast<unsigned char>(fileName[i])) || fileName[i] == '-' || fileName[i] == '_'
                                   || fileName[i] == ' ')) {
        ++i;
    }
    if (i < fileName.size()) {
        fileName.erase(0, i);
    }
    std::replace(fileName.begin(), fileName.end(), '-', ' ');
    std::replace(fileName.begin(), fileName.end(), '_', ' ');
    if (!fileName.empty()) {
        fileName[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(fileName[0])));
    }
    return fileName;
}

// ---- pattern categories

//! A pattern's folder relative to the library root -> {genre, kind}:
//! "House & EDM/Drums" -> {"House & EDM", "Drums"}; "Drums" -> {"Drums", ""}; "" -> {"", ""}.
//! Deeper folders keep only the first two levels.
inline std::pair<std::string, std::string> splitPatternFolder(const std::string& relativeDir)
{
    std::vector<std::string> parts;
    std::string current;
    for (const char c : relativeDir) {
        if (c == '/' || c == '\\') {
            if (!current.empty() && current != ".") {
                parts.push_back(current);
            }
            current.clear();
        } else {
            current += c;
        }
    }
    if (!current.empty() && current != ".") {
        parts.push_back(current);
    }
    return { parts.size() > 0 ? parts[0] : std::string(), parts.size() > 1 ? parts[1] : std::string() };
}

//! Drum patterns switch the track to a drum kit: anything in a "Drums" folder
inline bool isDrumPattern(const MidiPattern& pattern)
{
    return toLower(pattern.kind) == "drums" || toLower(pattern.category) == "drums";
}

//! The order of the kinds inside a genre; unknown kinds come last
inline int patternKindOrder(const std::string& kind)
{
    static const std::array<const char*, 5> order { "drums", "bass", "chords", "melodies", "arpeggios" };
    const std::string lower = toLower(kind);
    for (size_t i = 0; i < order.size(); ++i) {
        if (lower == order[i]) {
            return static_cast<int>(i);
        }
    }
    return lower.empty() ? -1 : static_cast<int>(order.size());
}

//! Genres alphabetically (case-insensitive), then kind order, then the kind's name, then the path
inline void sortPatterns(std::vector<MidiPattern>& patterns)
{
    std::stable_sort(patterns.begin(), patterns.end(), [](const MidiPattern& a, const MidiPattern& b) {
        const std::string ca = toLower(a.category), cb = toLower(b.category);
        if (ca != cb) {
            return ca < cb;
        }
        const int ka = patternKindOrder(a.kind), kb = patternKindOrder(b.kind);
        if (ka != kb) {
            return ka < kb;
        }
        if (toLower(a.kind) != toLower(b.kind)) {
            return toLower(a.kind) < toLower(b.kind);
        }
        return toLower(a.path) < toLower(b.path);
    });
}

//! daw/main: the General MIDI sound a pattern is previewed with when its track has no sound picked
struct PatternPreviewSound {
    int bank = 0;    //!< 128 = drum kits
    int program = 0;
};

//! Drums on a drum kit, bass on a bass, chords and melodies on a piano, with a few genre
//! flavours (synths for electronic genres, guitars for rock and country, strings for cinematic…).
//! A preset missing from the SoundFont falls back to the bank's first one when it plays.
inline PatternPreviewSound patternPreviewSound(const MidiPattern& pattern)
{
    const std::string genre = toLower(pattern.category);
    const auto genreIs = [&genre](std::initializer_list<const char*> names) {
        for (const char* name : names) {
            if (genre.find(name) != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    const bool electronic = genreIs({ "house", "edm", "techno", "drum & bass", "synthwave", "trap" });
    const bool chiptune = genreIs({ "video game", "chiptune" });

    if (isDrumPattern(pattern)) {
        // GM2 / GS kits: 0 Standard, 16 Power, 25 TR-808, 32 Jazz, 40 Brush
        if (electronic || genreIs({ "hip-hop", "lo-fi" })) {
            return { 128, 25 };
        }
        if (genreIs({ "jazz" })) {
            return { 128, 40 };
        }
        if (genreIs({ "rock", "metal" })) {
            return { 128, 16 };
        }
        return { 128, 0 };
    }

    const std::string kind = toLower(pattern.kind);
    if (kind == "bass") {
        if (electronic || chiptune || genreIs({ "hip-hop", "afrobeats" })) {
            return { 0, 38 };  // Synth Bass 1
        }
        if (genreIs({ "jazz", "blues", "folk", "country", "classical", "ambient" })) {
            return { 0, 32 };  // Acoustic Bass
        }
        if (genreIs({ "rock", "metal" })) {
            return { 0, 34 };  // Picked Bass
        }
        return { 0, 33 };      // Fingered Bass
    }

    if (chiptune) {
        return { 0, 80 };      // Square Lead
    }
    if (kind == "chords") {
        if (electronic) {
            return { 0, 90 };  // Polysynth
        }
        if (genreIs({ "metal" })) {
            return { 0, 30 };  // Distortion Guitar
        }
        if (genreIs({ "rock" })) {
            return { 0, 29 };  // Overdriven Guitar
        }
        if (genreIs({ "country", "folk" })) {
            return { 0, 25 };  // Steel-string Guitar
        }
        if (genreIs({ "gospel", "reggae" })) {
            return { 0, 16 };  // Drawbar Organ
        }
        if (genreIs({ "jazz", "lo-fi", "r&b", "funk" })) {
            return { 0, 4 };   // Electric Piano 1
        }
        if (genreIs({ "ambient" })) {
            return { 0, 48 };  // Strings
        }
        return { 0, 0 };       // Acoustic Grand Piano
    }
    if (kind == "arpeggios") {
        if (electronic) {
            return { 0, 81 };  // Saw Lead
        }
        if (genreIs({ "ambient", "classical" })) {
            return { 0, 46 };  // Harp
        }
        return { 0, 0 };
    }
    // Melodies and anything else
    if (electronic) {
        return { 0, 81 };      // Saw Lead
    }
    if (genreIs({ "folk" })) {
        return { 0, 73 };      // Flute
    }
    if (genreIs({ "jazz", "blues" })) {
        return { 0, 66 };      // Tenor Sax
    }
    if (genreIs({ "country", "rock", "metal" })) {
        return { 0, 27 };      // Clean Electric Guitar
    }
    if (genreIs({ "ambient" })) {
        return { 0, 48 };      // Strings
    }
    return { 0, 0 };
}

struct PatternGroup {
    std::string category;
    std::vector<size_t> patterns; //!< indices into the list given to groupPatterns
};

//! Consecutive patterns of the same genre (case-insensitive) form one group; sort first
inline std::vector<PatternGroup> groupPatterns(const std::vector<MidiPattern>& patterns)
{
    std::vector<PatternGroup> groups;
    for (size_t i = 0; i < patterns.size(); ++i) {
        if (groups.empty() || toLower(groups.back().category) != toLower(patterns[i].category)) {
            groups.push_back({ patterns[i].category, {} });
        }
        groups.back().patterns.push_back(i);
    }
    return groups;
}

// ---- instrument families

constexpr int DRUM_KIT_BANK = 128;

//! General MIDI families: programs in blocks of 8, then the drum kits (bank 128)
enum class InstrumentFamily {
    Piano = 0,
    ChromaticPercussion,
    Organ,
    Guitar,
    Bass,
    Strings,
    Ensemble,
    Brass,
    Reed,
    Pipe,
    SynthLead,
    SynthPad,
    SynthEffects,
    Ethnic,
    Percussive,
    SoundEffects,
    DrumKits,
};

constexpr int INSTRUMENT_FAMILY_COUNT = static_cast<int>(InstrumentFamily::DrumKits) + 1;

inline InstrumentFamily instrumentFamily(int bank, int program)
{
    if (bank == DRUM_KIT_BANK) {
        return InstrumentFamily::DrumKits;
    }
    return static_cast<InstrumentFamily>(std::clamp(program, 0, 127) / 8);
}

struct InstrumentGroup {
    InstrumentFamily family = InstrumentFamily::Piano;
    std::vector<size_t> instruments; //!< indices into the list given to groupInstruments
};

//! The families that have presets, in General MIDI order; inside a family by program, then bank
inline std::vector<InstrumentGroup> groupInstruments(const std::vector<SoundFontInstrument>& instruments)
{
    std::vector<InstrumentGroup> groups;
    for (int f = 0; f < INSTRUMENT_FAMILY_COUNT; ++f) {
        InstrumentGroup group { static_cast<InstrumentFamily>(f), {} };
        for (size_t i = 0; i < instruments.size(); ++i) {
            if (instrumentFamily(instruments[i].bank, instruments[i].program) == group.family) {
                group.instruments.push_back(i);
            }
        }
        std::stable_sort(group.instruments.begin(), group.instruments.end(), [&](size_t a, size_t b) {
            const auto& ia = instruments[a];
            const auto& ib = instruments[b];
            return ia.program != ib.program ? ia.program < ib.program : ia.bank < ib.bank;
        });
        if (!group.instruments.empty()) {
            groups.push_back(std::move(group));
        }
    }
    return groups;
}
}
