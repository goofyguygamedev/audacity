/*
* Audacity: A Digital Audio Editor
*
* daw/main: pure helpers for the SoundFont and pattern libraries (unit-tested).
*/
#pragma once

#include <algorithm>
#include <optional>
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

    // daw/main: for browsing and search (library.json, or worked out from the file; see patterntags.h)
    std::string role;              //!< drums, percussion, bass, keys, pad, lead, arp, strings, guitar…
    std::vector<std::string> tags; //!< patterntag ids
    int bars = 0;                  //!< 0 = not known
    int beatsPerBar = 4;
    std::string source;            //!< "generated", "recorded" or "user"
    int soundBank = -1;            //!< the sound it suits best, if the library says so (-1 = not given)
    int soundProgram = -1;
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

//! SoundFonts with drum kits only (shipped with the app): never picked as the default by themselves,
//! or melodic tracks would play drums
inline bool isDrumOnlySoundFont(const std::string& name)
{
    return toLower(name) == "synth-drum-kits.sf3";
}

//! The shipped synthesized instruments (ADR-0026): melodic, but only some General MIDI programs, so any other
//! SoundFont the user installed makes a better default
inline bool isBuiltInPartialSoundFont(const std::string& name)
{
    return toLower(name) == "synth-orchestra.sf3";
}

//! The chosen default if it is available, else the first preferred one found, else the first SoundFont that
//! isn't one of the built-in ones, else the built-in instruments, else the first one (the built-in drum kits)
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
    for (const SoundFontFile& f : available) {
        if (!isDrumOnlySoundFont(f.name) && !isBuiltInPartialSoundFont(f.name)) {
            return f.path;
        }
    }
    for (const SoundFontFile& f : available) {
        if (!isDrumOnlySoundFont(f.name)) {
            return f.path;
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
    static const std::array<const char*, 7> order { "drums", "bass", "chords", "pads", "drones", "melodies", "arpeggios" };
    const std::string lower = toLower(kind);
    for (size_t i = 0; i < order.size(); ++i) {
        if (lower == order[i]) {
            return static_cast<int>(i);
        }
    }
    return lower.empty() ? -1 : static_cast<int>(order.size());
}

//! a < b, case-insensitive, with runs of digits compared as numbers ("9-x" < "10-x")
inline bool naturalLess(const std::string& a, const std::string& b)
{
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const unsigned char ca = a[i], cb = b[j];
        if (std::isdigit(ca) && std::isdigit(cb)) {
            size_t ie = i, je = j;
            while (ie < a.size() && std::isdigit(static_cast<unsigned char>(a[ie]))) {
                ++ie;
            }
            while (je < b.size() && std::isdigit(static_cast<unsigned char>(b[je]))) {
                ++je;
            }
            std::string na = a.substr(i, ie - i), nb = b.substr(j, je - j);
            na.erase(0, std::min(na.find_first_not_of('0'), na.size() - 1));
            nb.erase(0, std::min(nb.find_first_not_of('0'), nb.size() - 1));
            if (na.size() != nb.size()) {
                return na.size() < nb.size();
            }
            if (na != nb) {
                return na < nb;
            }
            i = ie;
            j = je;
            continue;
        }
        const char la = static_cast<char>(std::tolower(ca)), lb = static_cast<char>(std::tolower(cb));
        if (la != lb) {
            return la < lb;
        }
        ++i;
        ++j;
    }
    return a.size() - i < b.size() - j;
}

//! Genres alphabetically (case-insensitive), then kind order, then the kind's name, then the path
//! (numbers in it by value, so "100-x" comes after "99-x")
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
        return naturalLess(a.path, b.path);
    });
}

//! daw/main: a note of a sound preview (the play buttons in the instrument and sound menus), in seconds
struct SoundPreviewNote {
    double start = 0.0;
    double end = 0.0;
    int pitch = 60;
    int velocity = 100;
};

//! What a sound preview plays, over and over every loopSeconds: a C major scale up from middle C
//! (C D E F G A B C) and then the C major chord; on a drum kit, a bar of a simple beat instead.
inline std::vector<SoundPreviewNote> soundPreviewNotes(bool drumKit, double& loopSeconds)
{
    std::vector<SoundPreviewNote> notes;
    if (drumKit) {
        constexpr double step = 0.3; // eighth notes at 100 BPM
        for (int i = 0; i < 8; ++i) {
            const double t = i * step;
            notes.push_back({ t, t + 0.1, i == 7 ? 46 : 42, i % 2 == 0 ? 90 : 65 }); // closed hi-hat, open on the last
            if (i == 0 || i == 3 || i == 4) {
                notes.push_back({ t, t + 0.1, 36, 110 }); // kick
            }
            if (i == 2 || i == 6) {
                notes.push_back({ t, t + 0.1, 38, 105 }); // snare
            }
        }
        notes.push_back({ 0.0, 0.1, 49, 80 }); // crash on the one
        loopSeconds = 8 * step;
        return notes;
    }
    constexpr int scale[] = { 60, 62, 64, 65, 67, 69, 71, 72 };
    constexpr double step = 0.28;
    double t = 0.0;
    for (const int pitch : scale) {
        notes.push_back({ t, t + step * 0.9, pitch, 96 });
        t += step;
    }
    for (const int pitch : { 60, 64, 67, 72 }) {
        notes.push_back({ t, t + 1.2, pitch, 84 });
    }
    loopSeconds = t + 1.9; // the chord rings out before the scale starts again
    return notes;
}

//! Identifies a sound preview (which SoundFont preset is playing)
inline std::string soundPreviewKey(const std::string& soundFontPath, int bank, int program)
{
    return "sound|" + soundFontPath + "|" + std::to_string(bank) + "|" + std::to_string(program);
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
    if (pattern.soundBank >= 0 && pattern.soundProgram >= 0) {
        return { pattern.soundBank, std::clamp(pattern.soundProgram, 0, 127) };
    }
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
    if (kind == "pads" || kind == "drones") {
        if (genreIs({ "ambient", "cinematic", "classical" })) {
            return { 0, 49 };  // Slow Strings
        }
        if (electronic || chiptune) {
            return { 0, 90 };  // Polysynth
        }
        return { 0, 89 };      // Warm Pad
    }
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

//! A short pick of a genre's patterns for a menu: the first perKind of each kind, in the group's order
//! (the hand-made ones are numbered first). Recorded live loops are only used for a kind that has
//! nothing else. The full list is in the Library panel.
inline std::vector<size_t> pickMenuPatterns(const std::vector<MidiPattern>& patterns, const std::vector<size_t>& group,
                                            size_t perKind)
{
    std::vector<size_t> result;
    size_t start = 0;
    while (start < group.size()) {
        const std::string kind = toLower(patterns[group[start]].kind);
        size_t end = start;
        while (end < group.size() && toLower(patterns[group[end]].kind) == kind) {
            ++end;
        }
        const bool hasMade = std::any_of(group.begin() + start, group.begin() + end,
                                         [&](size_t i) { return toLower(patterns[i].source) != "recorded"; });
        size_t taken = 0;
        for (size_t j = start; j < end && taken < perKind; ++j) {
            if (hasMade && toLower(patterns[group[j]].source) == "recorded") {
                continue;
            }
            result.push_back(group[j]);
            ++taken;
        }
        start = end;
    }
    return result;
}

//! daw/main: pickMenuPatterns with the user's favourites first in each kind's zone: every favourite of
//! the genre (in list order), then the usual first ones that aren't favourites. A favourite that the
//! short pick would leave out is shown too.
template<typename IsFavourite>
std::vector<size_t> pickMenuPatternsWithFavourites(const std::vector<MidiPattern>& patterns, const std::vector<size_t>& group,
                                                   size_t perKind, IsFavourite isFavourite)
{
    const std::vector<size_t> picks = pickMenuPatterns(patterns, group, perKind);
    std::vector<size_t> result;
    size_t start = 0;
    while (start < group.size()) {
        const std::string kind = toLower(patterns[group[start]].kind);
        size_t end = start;
        while (end < group.size() && toLower(patterns[group[end]].kind) == kind) {
            ++end;
        }
        for (size_t j = start; j < end; ++j) {
            if (isFavourite(group[j])) {
                result.push_back(group[j]);
            }
        }
        for (const size_t i : picks) {
            if (toLower(patterns[i].kind) == kind && !isFavourite(i)) {
                result.push_back(i);
            }
        }
        start = end;
    }
    return result;
}

//! daw/main: favourite sounds share the Library's favourites file, with their own key prefixes.
//! A preset: "sound:<soundfont file, lower case>|<bank>|<program>|<preset name>" (the name, so menus
//! can list favourites of other SoundFonts without reading them); a SoundFont: "soundfont:<file, lower case>".
inline std::string soundFavouriteKey(const std::string& soundFontFileName, int bank, int program, const std::string& name)
{
    return "sound:" + toLower(soundFontFileName) + "|" + std::to_string(bank) + "|" + std::to_string(program) + "|" + name;
}

inline std::string soundFontFavouriteKey(const std::string& soundFontFileName)
{
    return "soundfont:" + toLower(soundFontFileName);
}

struct SoundFavourite {
    std::string soundFontFileName; //!< lower case
    int bank = 0;
    int program = 0;
    std::string name;
};

//! A preset favourite's parts; nullopt for other keys (patterns, SoundFonts) and junk
inline std::optional<SoundFavourite> parseSoundFavouriteKey(const std::string& key)
{
    static const std::string prefix = "sound:";
    if (key.rfind(prefix, 0) != 0) {
        return std::nullopt;
    }
    const size_t a = key.find('|', prefix.size());
    const size_t b = a == std::string::npos ? a : key.find('|', a + 1);
    const size_t c = b == std::string::npos ? b : key.find('|', b + 1);
    if (c == std::string::npos || a == prefix.size()) {
        return std::nullopt;
    }
    SoundFavourite f;
    f.soundFontFileName = key.substr(prefix.size(), a - prefix.size());
    try {
        size_t used = 0;
        const std::string bank = key.substr(a + 1, b - a - 1);
        const std::string program = key.substr(b + 1, c - b - 1);
        f.bank = std::stoi(bank, &used);
        if (used != bank.size()) {
            return std::nullopt;
        }
        f.program = std::stoi(program, &used);
        if (used != program.size()) {
            return std::nullopt;
        }
    } catch (...) {
        return std::nullopt;
    }
    if (f.bank < 0 || f.bank > 128 || f.program < 0 || f.program > 127) {
        return std::nullopt;
    }
    f.name = key.substr(c + 1);
    return f;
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
