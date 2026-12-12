/*
* Audacity: A Digital Audio Editor
*
* daw/main: tags for MIDI patterns (browse and search), worked out from the notes alone.
* share/patterns/generate.py uses the same rules (infer_tags) for the built-in library, which it
* writes to library.json; these tag user files that aren't in an index. Unit-tested.
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace au::miditrack {
//! A note of a pattern file, in beats (quarter notes) from its start
struct PatternNote {
    double startBeats = 0.0;
    double lengthBeats = 0.0;
    int pitch = 60;
    int velocity = 100;
};

//! Tag ids, as library.json stores them. Pairs: relaxed/intense, sparse/busy, sustained/rhythmic,
//! dark/cheerful, single/ensemble, acoustic/electronic. "human" marks recorded performances.
namespace patterntag {
inline constexpr const char* Relaxed = "relaxed";
inline constexpr const char* Intense = "intense";
inline constexpr const char* Sparse = "sparse";
inline constexpr const char* Busy = "busy";
inline constexpr const char* Sustained = "sustained";
inline constexpr const char* Rhythmic = "rhythmic";
inline constexpr const char* Dark = "dark";
inline constexpr const char* Cheerful = "cheerful";
inline constexpr const char* Single = "single";
inline constexpr const char* Ensemble = "ensemble";
inline constexpr const char* Acoustic = "acoustic";
inline constexpr const char* Electronic = "electronic";
inline constexpr const char* Human = "human";
}

struct PatternFacts {
    int bars = 1;
    std::vector<std::string> tags;
};

//! The default role of a pattern kind (library.json may say otherwise): Drums -> drums, Bass -> bass,
//! Chords -> keys, Melodies -> lead, Arpeggios -> arp, Pads/Drones -> pad; unknown kinds -> keys
inline std::string patternRoleForKind(const std::string& kind)
{
    std::string k = kind;
    std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    static const std::map<std::string, std::string> roles {
        { "drums", "drums" }, { "percussion", "percussion" }, { "bass", "bass" }, { "chords", "keys" },
        { "melodies", "lead" }, { "arpeggios", "arp" }, { "pads", "pad" }, { "drones", "pad" },
    };
    const auto it = roles.find(k);
    return it != roles.end() ? it->second : std::string("keys");
}

//! Bars and tags from the notes (see generate.py's infer_tags):
//! - sparse: at most 1 onset per beat; busy: 3 or more
//! - relaxed / intense: mean velocity + 4 x onsets per beat (capped at 4) below 88 / at least 108
//! - drums are rhythmic; other notes sustained when a beat or longer on average, rhythmic under half a beat
//! - ensemble when at least half the onsets start 2+ notes together, else single
//! - dark / cheerful: the lowest note of the first bar is the tonic; its minor third against its
//!   major third, weighted by length
inline PatternFacts inferPatternTags(const std::vector<PatternNote>& notes, int beatsPerBar, bool isDrums)
{
    PatternFacts facts;
    if (notes.empty() || beatsPerBar <= 0) {
        return facts;
    }
    constexpr int TPQ = 480;
    double end = 0.0, velocity = 0.0, length = 0.0;
    std::map<long, int> onsets; // tick -> notes starting there
    for (const PatternNote& n : notes) {
        end = std::max(end, n.startBeats + n.lengthBeats);
        velocity += n.velocity;
        length += n.lengthBeats;
        ++onsets[std::lround(n.startBeats * TPQ)];
    }
    velocity /= notes.size();
    length /= notes.size();
    facts.bars = std::max(1, static_cast<int>(std::ceil(end / beatsPerBar - 1e-6)));
    const double density = static_cast<double>(onsets.size()) / (facts.bars * beatsPerBar);

    auto& tags = facts.tags;
    if (density <= 1.0) {
        tags.push_back(patterntag::Sparse);
    } else if (density >= 3.0) {
        tags.push_back(patterntag::Busy);
    }
    const double intensity = velocity + 4.0 * std::min(density, 4.0);
    if (intensity < 88) {
        tags.push_back(patterntag::Relaxed);
    } else if (intensity >= 108) {
        tags.push_back(patterntag::Intense);
    }
    if (isDrums) {
        tags.push_back(patterntag::Rhythmic);
        return facts;
    }
    if (length >= 1.0) {
        tags.push_back(patterntag::Sustained);
    } else if (length < 0.5) {
        tags.push_back(patterntag::Rhythmic);
    }
    size_t chords = 0;
    for (const auto& [tick, count] : onsets) {
        chords += count >= 2 ? 1 : 0;
    }
    tags.push_back(chords * 2 >= onsets.size() ? patterntag::Ensemble : patterntag::Single);

    double weights[12] = {};
    int lowest = 128;
    for (const PatternNote& n : notes) {
        const int pitch = std::clamp(n.pitch, 0, 127);
        weights[pitch % 12] += n.lengthBeats;
        if (n.startBeats < beatsPerBar) {
            lowest = std::min(lowest, pitch);
        }
    }
    if (lowest < 128) {
        const double minor = weights[(lowest + 3) % 12];
        const double major = weights[(lowest + 4) % 12];
        if (minor != major) {
            tags.push_back(minor > major ? patterntag::Dark : patterntag::Cheerful);
        }
    }
    return facts;
}

inline bool hasPatternTag(const std::vector<std::string>& tags, const std::string& tag)
{
    return std::find(tags.begin(), tags.end(), tag) != tags.end();
}
}
