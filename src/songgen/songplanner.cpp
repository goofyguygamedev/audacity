/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator: options + seed -> song plan (ADR-0023)
*
* How a song is made:
*  1. genre (weighted by mood), meter (3/4 only where the genre has enough), shape, tempo
*  2. sections from the shape and length, each with an energy (intro soft, chorus/drop loud)
*  3. parts (drums, bass, chords, …): the band; each gets an energy threshold, so layers come in
*     as the song gets louder (pads first, drums and arps later, a counter melody only at the top)
*  4. patterns per part for quiet / loud / contrast sections, scored by tags (energy and mood) and,
*     for harmony, by the progression they were built on, so chords, bass and melody agree
*  5. clips: one loop box per part per section, drum fills before louder sections, fades
*  6. instruments (genre, surprise or wild), a mix, names and a title
*/
#include "songplanner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>

#include "framework/global/translation.h"

using namespace au::songgen;
using au::miditrack::MidiPattern;

namespace {
std::string lower(const std::string& s)
{
    return au::miditrack::toLower(s);
}

bool hasTag(const MidiPattern& p, const char* tag)
{
    return std::find(p.tags.begin(), p.tags.end(), tag) != p.tags.end();
}

// ---- genres

struct GenreProfile {
    const char* match;  //!< lower-case part of the genre's name; the first match wins
    int minBpm;
    int maxBpm;
    SongForm form;
    double drumChance;  //!< chance of drums when the band is picked automatically
    double minorBias;   //!< chance of a minor key with no mood
};

// Order matters: "dream pop" before "pop", "cinematic underscore" before "ambient & cinematic"
const GenreProfile PROFILES[] = {
    { "drum & bass", 168, 176, SongForm::BuildAndDrop, 1.0, 0.7 },
    { "techno", 124, 134, SongForm::BuildAndDrop, 1.0, 0.7 },
    { "house", 120, 128, SongForm::BuildAndDrop, 1.0, 0.5 },
    { "synthwave", 86, 118, SongForm::VerseChorus, 1.0, 0.6 },
    { "hip-hop", 74, 94, SongForm::BeatTape, 1.0, 0.6 },
    { "lo-fi", 70, 88, SongForm::BeatTape, 0.95, 0.5 },
    { "chill", 84, 104, SongForm::Evolving, 0.8, 0.5 },
    { "dream pop", 80, 108, SongForm::VerseChorus, 0.85, 0.5 },
    { "pop", 96, 124, SongForm::VerseChorus, 1.0, 0.35 },
    { "afrobeats", 100, 116, SongForm::VerseChorus, 1.0, 0.45 },
    { "metal", 112, 168, SongForm::VerseChorus, 1.0, 0.85 },
    { "rock", 100, 140, SongForm::VerseChorus, 1.0, 0.4 },
    { "funk", 96, 116, SongForm::VerseChorus, 1.0, 0.45 },
    { "neo-soul", 70, 92, SongForm::VerseChorus, 0.95, 0.5 },
    { "r&b", 66, 94, SongForm::VerseChorus, 1.0, 0.5 },
    { "gospel", 70, 104, SongForm::VerseChorus, 0.9, 0.2 },
    { "jazz", 100, 168, SongForm::Jam, 1.0, 0.4 },
    { "blues", 70, 112, SongForm::Jam, 1.0, 0.3 },
    { "bossa", 120, 140, SongForm::Jam, 1.0, 0.45 },
    { "latin", 92, 124, SongForm::VerseChorus, 1.0, 0.5 },
    { "reggae", 70, 90, SongForm::VerseChorus, 1.0, 0.4 },
    { "country", 92, 124, SongForm::VerseChorus, 1.0, 0.15 },
    { "folk", 92, 124, SongForm::VerseChorus, 0.75, 0.4 },
    { "singer-songwriter", 74, 106, SongForm::VerseChorus, 0.6, 0.4 },
    { "classical", 66, 112, SongForm::Evolving, 0.15, 0.5 },
    { "cinematic underscore", 60, 86, SongForm::Evolving, 0.3, 0.65 },
    { "ambient", 60, 86, SongForm::Evolving, 0.3, 0.5 },
    { "new age", 54, 76, SongForm::Evolving, 0.1, 0.3 },
    { "lullaby", 60, 80, SongForm::Evolving, 0.05, 0.2 },
    { "video game", 110, 150, SongForm::GameLoop, 0.95, 0.4 },
};
const GenreProfile DEFAULT_PROFILE { "", 90, 124, SongForm::VerseChorus, 0.9, 0.4 };

const GenreProfile& profileFor(const std::string& genre)
{
    const std::string g = lower(genre);
    for (const GenreProfile& p : PROFILES) {
        if (g.find(p.match) != std::string::npos) {
            return p;
        }
    }
    return DEFAULT_PROFILE;
}

// ---- parts and pattern kinds

bool isDrumPart(Part part)
{
    return part == Part::Drums || part == Part::Percussion;
}

//! The folder kind a part plays
bool kindFits(Part part, const MidiPattern& p)
{
    if (isDrumPart(part)) {
        return au::miditrack::isDrumPattern(p);
    }
    const std::string kind = lower(p.kind);
    switch (part) {
    case Part::Bass: return kind == "bass";
    case Part::Chords: return kind == "chords";
    case Part::Pad: return kind == "pads";
    case Part::Melody:
    case Part::Counter: return kind == "melodies";
    case Part::Arp: return kind == "arpeggios";
    case Part::Drone: return kind == "drones";
    default: break;
    }
    return false;
}

//! What a part plays when its genre has none of its own kind
bool fallbackFits(Part part, const MidiPattern& p)
{
    const std::string kind = lower(p.kind);
    switch (part) {
    case Part::Pad: return kind == "chords" && hasTag(p, "sustained");
    case Part::Drone: return kind == "pads" && hasTag(p, "sustained");
    case Part::Counter: return kind == "arpeggios" && hasTag(p, "sparse");
    default: break;
    }
    return false;
}

//! Top to bottom in the track list
int displayOrder(Part part)
{
    static const std::array<Part, 9> order { Part::Drums, Part::Percussion, Part::Bass, Part::Chords, Part::Pad, Part::Arp,
                                            Part::Melody, Part::Counter, Part::Drone };
    for (size_t i = 0; i < order.size(); ++i) {
        if (order[i] == part) {
            return static_cast<int>(i);
        }
    }
    return 99;
}

// ---- sections

struct SectionSpec {
    SectionKind kind;
    int bars;
    double energy;
};

std::vector<SectionSpec> formSections(SongForm form, SongLength length)
{
    using K = SectionKind;
    const int len = static_cast<int>(length);
    switch (form) {
    case SongForm::BuildAndDrop: {
        static const std::vector<SectionSpec> v[3] = {
            { { K::Intro, 8, .3 }, { K::Build, 8, .62 }, { K::Drop, 16, 1.0 }, { K::Outro, 4, .3 } },
            { { K::Intro, 8, .3 }, { K::Build, 8, .62 }, { K::Drop, 16, .95 }, { K::Breakdown, 8, .35 }, { K::Build, 8, .68 },
              { K::Drop, 16, 1.0 }, { K::Outro, 8, .3 } },
            { { K::Intro, 16, .28 }, { K::Build, 8, .6 }, { K::Drop, 16, .92 }, { K::Breakdown, 16, .35 }, { K::Build, 8, .7 },
              { K::Drop, 16, 1.0 }, { K::Breakdown, 8, .4 }, { K::Drop, 8, 1.0 }, { K::Outro, 16, .28 } },
        };
        return v[len];
    }
    case SongForm::BeatTape: {
        static const std::vector<SectionSpec> v[3] = {
            { { K::Intro, 4, .3 }, { K::Verse, 8, .6 }, { K::Hook, 8, .88 }, { K::Outro, 4, .3 } },
            { { K::Intro, 4, .3 }, { K::Verse, 16, .6 }, { K::Hook, 8, .88 }, { K::Verse, 16, .62 }, { K::Hook, 8, .92 },
              { K::Outro, 4, .3 } },
            { { K::Intro, 8, .3 }, { K::Verse, 16, .6 }, { K::Hook, 8, .88 }, { K::Verse, 16, .62 }, { K::Hook, 8, .92 },
              { K::Bridge, 8, .45 }, { K::Hook, 8, .95 }, { K::Outro, 8, .3 } },
        };
        return v[len];
    }
    case SongForm::Evolving: {
        static const std::vector<SectionSpec> v[3] = {
            { { K::Intro, 4, .2 }, { K::ThemeA, 8, .45 }, { K::ThemeB, 8, .7 }, { K::Outro, 4, .2 } },
            { { K::Intro, 4, .2 }, { K::ThemeA, 8, .4 }, { K::ThemeB, 8, .6 }, { K::ThemeA, 8, .7 }, { K::Climax, 8, .95 },
              { K::Outro, 8, .25 } },
            { { K::Intro, 8, .18 }, { K::ThemeA, 8, .35 }, { K::ThemeA, 8, .5 }, { K::ThemeB, 8, .62 }, { K::Bridge, 8, .4 },
              { K::ThemeB, 8, .75 }, { K::Climax, 16, .95 }, { K::ThemeA, 8, .45 }, { K::Outro, 8, .2 } },
        };
        return v[len];
    }
    case SongForm::GameLoop: {
        static const std::vector<SectionSpec> v[3] = {
            { { K::ThemeA, 8, .75 }, { K::ThemeB, 8, .9 } },
            { { K::Intro, 4, .45 }, { K::ThemeA, 8, .75 }, { K::ThemeB, 8, .9 }, { K::ThemeA, 8, .78 }, { K::ThemeB, 8, .95 } },
            { { K::Intro, 4, .45 }, { K::ThemeA, 8, .72 }, { K::ThemeB, 8, .88 }, { K::Bridge, 8, .5 }, { K::ThemeA, 8, .78 },
              { K::ThemeB, 8, .95 }, { K::Climax, 8, 1.0 } },
        };
        return v[len];
    }
    case SongForm::Jam: {
        static const std::vector<SectionSpec> v[3] = {
            { { K::Head, 8, .7 }, { K::Solo, 8, .85 }, { K::Head, 8, .75 } },
            { { K::Intro, 4, .35 }, { K::Head, 8, .7 }, { K::Solo, 16, .88 }, { K::Head, 8, .75 }, { K::Outro, 4, .3 } },
            { { K::Intro, 4, .35 }, { K::Head, 8, .65 }, { K::Head, 8, .72 }, { K::Solo, 16, .85 }, { K::Solo, 16, .92 },
              { K::Head, 8, .78 }, { K::Outro, 4, .3 } },
        };
        return v[len];
    }
    case SongForm::Loop: {
        static const int bars[3] = { 4, 8, 16 };
        return { { K::Loop, bars[len], .85 } };
    }
    case SongForm::Auto:
    case SongForm::VerseChorus:
        break;
    }
    static const std::vector<SectionSpec> v[3] = {
        { { K::Intro, 4, .3 }, { K::Verse, 8, .55 }, { K::Chorus, 8, .9 }, { K::Chorus, 8, 1.0 }, { K::Outro, 4, .25 } },
        { { K::Intro, 4, .3 }, { K::Verse, 8, .55 }, { K::Chorus, 8, .9 }, { K::Verse, 8, .6 }, { K::Chorus, 8, .95 },
          { K::Bridge, 8, .45 }, { K::Chorus, 8, 1.0 }, { K::Outro, 4, .25 } },
        { { K::Intro, 8, .3 }, { K::Verse, 16, .55 }, { K::PreChorus, 4, .7 }, { K::Chorus, 8, .9 }, { K::Verse, 16, .6 },
          { K::PreChorus, 4, .72 }, { K::Chorus, 8, .95 }, { K::Bridge, 8, .45 }, { K::Chorus, 8, 1.0 }, { K::Chorus, 8, 1.0 },
          { K::Outro, 8, .25 } },
    };
    return v[len];
}

//! Which pattern of a part a section uses: 0 quiet, 1 loud, 2 contrast
int slotFor(SectionKind kind)
{
    switch (kind) {
    case SectionKind::Chorus:
    case SectionKind::Drop:
    case SectionKind::Hook:
    case SectionKind::Solo:
    case SectionKind::ThemeB:
    case SectionKind::Climax:
    case SectionKind::Loop:
        return 1;
    case SectionKind::Bridge:
    case SectionKind::Breakdown:
        return 2;
    default:
        return 0;
    }
}

// ---- pattern scoring

void addMoodScore(double& s, const MidiPattern& p, Mood mood)
{
    const auto w = [&](const char* tag, double v) {
        if (hasTag(p, tag)) {
            s += v;
        }
    };
    switch (mood) {
    case Mood::Chill: w("relaxed", 1.5); w("sustained", .8); w("sparse", .5); w("intense", -1.5); w("busy", -.8); break;
    case Mood::Happy: w("cheerful", 1.5); w("dark", -1.5); w("rhythmic", .3); break;
    case Mood::Dark: w("dark", 1.8); w("cheerful", -1.5); break;
    case Mood::Epic: w("intense", 1.0); w("ensemble", .8); w("sustained", .4); w("sparse", -.5); break;
    case Mood::Dreamy: w("sustained", 1.5); w("relaxed", 1.0); w("sparse", .5); w("busy", -1.0); w("rhythmic", -.5); break;
    case Mood::Energetic: w("busy", 1.4); w("intense", 1.0); w("rhythmic", .5); w("relaxed", -1.2); w("sustained", -.5); break;
    case Mood::Any: break;
    }
}

bool goodLoopLength(int bars)
{
    return bars == 1 || bars == 2 || bars == 4 || bars == 8 || bars == 16;
}

//! Weighted random pick: weight = score², so good fits win most of the time but not always
const MidiPattern* pickPattern(const std::vector<const MidiPattern*>& pool, SongRandom& rng,
                               const std::function<double(const MidiPattern&)>& score)
{
    std::vector<double> weights;
    weights.reserve(pool.size());
    double total = 0.0;
    for (const MidiPattern* p : pool) {
        const double s = score(*p);
        const double w = s > 0.0 ? s * s : 0.0;
        weights.push_back(w);
        total += w;
    }
    if (total <= 0.0) {
        return nullptr;
    }
    double r = rng.real(0.0, total);
    for (size_t i = 0; i < pool.size(); ++i) {
        r -= weights[i];
        if (r < 0.0 && weights[i] > 0.0) {
            return pool[i];
        }
    }
    for (size_t i = pool.size(); i-- > 0;) {
        if (weights[i] > 0.0) {
            return pool[i];
        }
    }
    return nullptr;
}

// ---- instruments

constexpr int KITS[] = { 0, 8, 16, 24, 25, 32, 40, 48 };

const std::vector<int>& surprisePool(Part part)
{
    static const std::vector<int> bass { 32, 33, 34, 35, 36, 37, 38, 39, 43, 58, 70, 87 };
    static const std::vector<int> chords { 0, 1, 2, 4, 5, 6, 16, 17, 18, 19, 21, 24, 25, 26, 27, 29, 46, 48, 49, 52, 61, 62, 88, 89, 90 };
    static const std::vector<int> pad { 48, 49, 50, 51, 52, 53, 54, 88, 89, 90, 91, 92, 93, 94, 95, 19 };
    static const std::vector<int> lead { 0, 4, 8, 11, 12, 13, 22, 24, 26, 40, 41, 56, 57, 60, 64, 65, 66, 68, 71, 72, 73, 74, 75, 78,
                                         79, 80, 81, 82, 83, 84, 85, 105, 107, 108, 110, 114 };
    static const std::vector<int> arp { 0, 4, 6, 8, 9, 10, 11, 12, 13, 15, 24, 25, 45, 46, 80, 81, 98, 104, 105, 106, 107, 108, 112, 114 };
    static const std::vector<int> drone { 19, 20, 42, 48, 49, 52, 53, 88, 89, 91, 92, 94, 95 };
    switch (part) {
    case Part::Bass: return bass;
    case Part::Chords: return chords;
    case Part::Pad: return pad;
    case Part::Arp: return arp;
    case Part::Drone: return drone;
    default: break;
    }
    return lead;
}

struct MixDefault {
    double db;
    double pan;
};

MixDefault mixFor(Part part)
{
    switch (part) {
    case Part::Drums: return { -1.5, 0.0 };
    case Part::Percussion: return { -9.0, 0.3 };
    case Part::Bass: return { -3.0, 0.0 };
    case Part::Chords: return { -6.0, 0.2 };
    case Part::Pad: return { -9.0, 0.0 };
    case Part::Melody: return { -3.0, 0.05 };
    case Part::Counter: return { -7.5, 0.35 };
    case Part::Arp: return { -8.0, 0.4 };
    case Part::Drone: return { -11.0, 0.0 };
    case Part::Count: break;
    }
    return { -6.0, 0.0 };
}

// ---- titles

std::string makeTitle(Mood mood, SongRandom& rng)
{
    static const std::vector<std::string> adjectives { "Neon", "Velvet", "Midnight", "Paper", "Golden", "Electric", "Quiet", "Cosmic",
                                                       "Rainy", "Silver", "Crimson", "Hidden", "Endless", "Lucky", "Wandering",
                                                       "Glass", "Sleepy", "Wild", "Distant", "Secret", "Bright", "Hollow",
                                                       "Restless", "Gentle", "Sunlit", "Frozen", "Burning", "Little", "Lost",
                                                       "Northern", "Tangerine", "Copper", "Lunar", "Pixel", "Satin" };
    static const std::vector<std::string> nouns { "Lanterns", "Highway", "Gardens", "Signals", "Tides", "Arcade", "Comets", "Echoes",
                                                  "Satellites", "Harbor", "Postcards", "Fireflies", "Mirrors", "Rooftops", "Horizons",
                                                  "Circuits", "Daydreams", "Footsteps", "Avenue", "Orchard", "Skyline", "Embers",
                                                  "Waves", "Machines", "Meadow", "Static", "Thunder", "Clockwork", "Moonlight",
                                                  "Voyage", "Kites", "Islands", "Telescopes", "Paper Planes", "Weather" };
    static const std::vector<std::string> places { "the Rain", "Slow Motion", "Orbit", "the Deep End", "July", "Stereo", "Daylight",
                                                   "the Valley", "Low Light", "Blue", "the Afterglow", "Overdrive", "the Clouds" };
    std::vector<std::string> moodWords;
    switch (mood) {
    case Mood::Chill: moodWords = { "Slow", "Hazy", "Soft", "Lazy", "Mellow" }; break;
    case Mood::Happy: moodWords = { "Sunny", "Lucky", "Bouncy", "Candy", "Sparkling" }; break;
    case Mood::Dark: moodWords = { "Shadow", "Broken", "Haunted", "Black", "Cold" }; break;
    case Mood::Epic: moodWords = { "Rising", "Titan", "Infinite", "Glorious", "Mighty" }; break;
    case Mood::Dreamy: moodWords = { "Floating", "Cloud", "Starlit", "Hazy", "Drifting" }; break;
    case Mood::Energetic: moodWords = { "Turbo", "Rocket", "Hyper", "Wired", "Racing" }; break;
    case Mood::Any: break;
    }
    const auto pick = [&rng](const std::vector<std::string>& v) { return v[rng.below(v.size())]; };
    const std::string adjective = !moodWords.empty() && rng.chance(0.5) ? pick(moodWords) : pick(adjectives);
    const double r = rng.real(0.0, 1.0);
    if (r < 0.5) {
        return adjective + " " + pick(nouns);
    }
    if (r < 0.68) {
        return pick(nouns) + " in " + pick(places);
    }
    if (r < 0.82) {
        return "The " + adjective + " " + pick(nouns);
    }
    if (r < 0.94) {
        const std::string a = pick(nouns);
        std::string b = pick(nouns);
        if (b == a) {
            b = pick(nouns);
        }
        return a + " & " + b;
    }
    return adjective + " " + pick(nouns) + ", Pt. " + std::to_string(rng.range(2, 3));
}

std::string patternLabel(const MidiPattern& p)
{
    std::string label = p.category;
    for (const std::string& part : { p.kind, p.name }) {
        if (!part.empty()) {
            label += (label.empty() ? "" : " › ") + part;
        }
    }
    return label;
}

// ---- the band

struct PartPlan {
    Part part = Part::Melody;
    int layer = 1;                  //!< 2 for a second pad, …
    std::string genre;              //!< pool genre
    std::vector<const MidiPattern*> pool;
    std::array<const MidiPattern*, 3> picks { nullptr, nullptr, nullptr };
    double threshold = 0.0;         //!< plays in sections at least this loud
    double ceiling = 2.0;           //!< … and at most this loud (drones)
    std::vector<bool> plays;        //!< per section
};
}

// ---- public helpers

int au::songgen::loopBarsFor(const MidiPattern& pattern)
{
    const int bars = pattern.bars > 0 ? pattern.bars : 4;
    if (bars == 5 || bars == 9 || bars == 13 || bars == 17) {
        return bars - 1;
    }
    return bars;
}

std::string au::songgen::patternFamily(const MidiPattern& pattern)
{
    std::vector<std::string> words;
    std::string current;
    for (const char c : lower(pattern.name)) {
        if (c == ' ') {
            if (!current.empty()) {
                words.push_back(current);
            }
            current.clear();
        } else {
            current += c;
        }
    }
    if (!current.empty()) {
        words.push_back(current);
    }
    if (words.size() < 3 || words[0] == "live") {
        return {}; // a two-word name is a whole pattern name, not a progression plus a style
    }
    return words[0] + " " + words[1];
}

std::string au::songgen::generalMidiName(int bank, int program)
{
    if (bank == au::miditrack::DRUM_KIT_BANK) {
        switch (program) {
        case 0: return "Standard Kit";
        case 8: return "Room Kit";
        case 16: return "Power Kit";
        case 24: return "Electronic Kit";
        case 25: return "TR-808 Kit";
        case 32: return "Jazz Kit";
        case 40: return "Brush Kit";
        case 48: return "Orchestra Kit";
        default: return "Drum Kit " + std::to_string(program);
        }
    }
    static const char* names[128] = {
        "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honky-tonk Piano", "Electric Piano 1",
        "Electric Piano 2", "Harpsichord", "Clavi", "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone",
        "Tubular Bells", "Dulcimer", "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ", "Reed Organ", "Accordion",
        "Harmonica", "Tango Accordion", "Nylon Guitar", "Steel Guitar", "Jazz Guitar", "Clean Guitar", "Muted Guitar",
        "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics", "Acoustic Bass", "Fingered Bass", "Picked Bass",
        "Fretless Bass", "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2", "Violin", "Viola", "Cello", "Contrabass",
        "Tremolo Strings", "Pizzicato Strings", "Harp", "Timpani", "Strings", "Slow Strings", "Synth Strings 1",
        "Synth Strings 2", "Choir Aahs", "Voice Oohs", "Synth Voice", "Orchestra Hit", "Trumpet", "Trombone", "Tuba",
        "Muted Trumpet", "French Horn", "Brass Section", "Synth Brass 1", "Synth Brass 2", "Soprano Sax", "Alto Sax", "Tenor Sax",
        "Baritone Sax", "Oboe", "English Horn", "Bassoon", "Clarinet", "Piccolo", "Flute", "Recorder", "Pan Flute",
        "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina", "Square Lead", "Saw Lead", "Calliope Lead", "Chiff Lead",
        "Charang Lead", "Voice Lead", "Fifths Lead", "Bass & Lead", "New Age Pad", "Warm Pad", "Polysynth", "Choir Pad",
        "Bowed Pad", "Metallic Pad", "Halo Pad", "Sweep Pad", "Rain", "Soundtrack", "Crystal", "Atmosphere", "Brightness",
        "Goblins", "Echoes", "Sci-fi", "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bagpipe", "Fiddle", "Shanai",
        "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal",
        "Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone Ring", "Helicopter", "Applause", "Gunshot",
    };
    return names[std::clamp(program, 0, 127)];
}

uint64_t au::songgen::mixSeed(uint64_t value)
{
    SongRandom rng(value);
    const uint64_t seed = rng.next() % 1000000000ull; // short enough to read out and type
    return seed == 0 ? 1 : seed;
}

std::vector<std::string> au::songgen::songGenres(const std::vector<MidiPattern>& library)
{
    std::map<std::string, std::pair<int, bool> > counts; // patterns, has harmony
    for (const MidiPattern& p : library) {
        if (p.category.empty()) {
            continue;
        }
        auto& c = counts[p.category];
        c.first++;
        if (!au::miditrack::isDrumPattern(p) && !p.kind.empty()) {
            c.second = true;
        }
    }
    std::vector<std::string> genres;
    for (const auto& [genre, c] : counts) {
        if (c.first >= 6 && c.second) {
            genres.push_back(genre);
        }
    }
    return genres;
}

SongOptions au::songgen::randomOptions(uint64_t seed, const std::vector<std::string>& genres)
{
    SongRandom rng(seed ^ 0x5EED5EED5EED5EEDull);
    SongOptions o;
    o.seed = seed;
    o.genre = !genres.empty() && rng.chance(0.85) ? genres[rng.below(genres.size())] : std::string();
    o.blendGenre = rng.chance(0.2) ? "*" : "";
    o.mood = rng.chance(0.3) ? Mood::Any : static_cast<Mood>(1 + rng.below(6));
    o.form = rng.chance(0.8) ? SongForm::Auto : static_cast<SongForm>(1 + rng.below(7));
    const double l = rng.real(0.0, 1.0);
    o.length = l < 0.25 ? SongLength::Short : l < 0.8 ? SongLength::Medium : SongLength::Long;
    o.tempo = rng.chance(0.1) ? static_cast<double>(rng.range(60, 180)) : 0.0;
    o.key = KeyChoice::Auto;
    o.trackCount = rng.range(2, 8);
    o.parts = ALL_PARTS;
    const double s = rng.real(0.0, 1.0);
    o.sounds = s < 0.55 ? SoundStyle::Genre : s < 0.87 ? SoundStyle::Surprise : SoundStyle::Wild;
    o.humanize = true;
    o.fades = true;
    o.sectionLabels = true;
    return o;
}

// ---- the plan

SongPlan au::songgen::planSong(const std::vector<MidiPattern>& library, const SongOptions& opt, const InstrumentNamer& namer)
{
    SongRandom rng(opt.seed);
    SongPlan plan;
    plan.seed = opt.seed;
    plan.mood = opt.mood;

    const std::vector<std::string> genres = songGenres(library);
    if (genres.empty()) {
        plan.error = muse::trc("songgen", "No patterns were found, so there is nothing to make a song from.");
        return plan;
    }

    // 1. Genre: the one asked for, else a random one (genres that suit the mood are likelier)
    if (std::find(genres.begin(), genres.end(), opt.genre) != genres.end()) {
        plan.genre = opt.genre;
    } else {
        const char* moodTag = nullptr;
        switch (opt.mood) {
        case Mood::Chill: moodTag = "relaxed"; break;
        case Mood::Happy: moodTag = "cheerful"; break;
        case Mood::Dark: moodTag = "dark"; break;
        case Mood::Epic: moodTag = "intense"; break;
        case Mood::Dreamy: moodTag = "sustained"; break;
        case Mood::Energetic: moodTag = "busy"; break;
        case Mood::Any: break;
        }
        std::map<std::string, std::pair<int, int> > fit; // matching, total
        for (const MidiPattern& p : library) {
            auto& f = fit[p.category];
            f.second++;
            f.first += moodTag && hasTag(p, moodTag) ? 1 : 0;
        }
        double total = 0.0;
        std::vector<double> weights;
        for (const std::string& g : genres) {
            const auto& f = fit[g];
            const double w = 1.0 + (moodTag ? 4.0 * f.first / std::max(1, f.second) : 0.0);
            weights.push_back(w);
            total += w;
        }
        double r = rng.real(0.0, total);
        plan.genre = genres.back();
        for (size_t i = 0; i < genres.size(); ++i) {
            r -= weights[i];
            if (r < 0.0) {
                plan.genre = genres[i];
                break;
            }
        }
    }
    const GenreProfile& profile = profileFor(plan.genre);

    // A second genre for some parts
    if (!opt.blendGenre.empty()) {
        if (opt.blendGenre == "*") {
            std::vector<std::string> others;
            for (const std::string& g : genres) {
                if (g != plan.genre) {
                    others.push_back(g);
                }
            }
            plan.blendGenre = others.empty() ? std::string() : others[rng.below(others.size())];
        } else if (opt.blendGenre != plan.genre && std::find(genres.begin(), genres.end(), opt.blendGenre) != genres.end()) {
            plan.blendGenre = opt.blendGenre;
        }
    }

    // 2. Meter: the project's, or 3/4 where the genre is mostly in 3 (sometimes where it has a fair few)
    plan.beatUnit = 4;
    if (opt.useProjectMusic) {
        plan.beatsPerBar = std::max(1, opt.project.beatsPerBar);
        plan.beatUnit = std::max(1, opt.project.beatUnit);
    } else {
        int inThree = 0;
        int total = 0;
        for (const MidiPattern& p : library) {
            if (p.category == plan.genre) {
                ++total;
                inThree += p.beatsPerBar == 3 ? 1 : 0;
            }
        }
        plan.beatsPerBar = (inThree * 2 >= total || (inThree >= 12 && rng.chance(0.2))) ? 3 : 4;
    }
    std::vector<const MidiPattern*> meterPool;
    for (const MidiPattern& p : library) {
        if (p.beatsPerBar == plan.beatsPerBar) {
            meterPool.push_back(&p);
        }
    }
    if (meterPool.empty()) {
        //: %1 is a time signature such as 6/8
        plan.error = muse::qtrc("songgen", "There are no patterns in %1 time.")
                     .arg(QString::fromStdString(std::to_string(plan.beatsPerBar) + "/" + std::to_string(plan.beatUnit))).toStdString();
        return plan;
    }

    // 3. Shape and tempo
    plan.form = opt.form != SongForm::Auto ? opt.form : profile.form;
    plan.loops = plan.form == SongForm::GameLoop;
    if (opt.useProjectMusic && opt.project.tempo > 0.0) {
        plan.tempo = opt.project.tempo;
    } else if (opt.tempo > 0.0) {
        plan.tempo = opt.tempo;
    } else {
        double tempo = rng.real(profile.minBpm, profile.maxBpm + 1);
        switch (opt.mood) {
        case Mood::Chill:
        case Mood::Dreamy: tempo *= 0.93; break;
        case Mood::Energetic: tempo *= 1.07; break;
        default: break;
        }
        plan.tempo = std::floor(tempo);
    }
    plan.tempo = std::clamp(plan.tempo, 30.0, 300.0);
    plan.setTempo = !opt.useProjectMusic;

    // 4. Sections
    int bar = 0;
    std::map<SectionKind, int> numbers;
    for (const SectionSpec& spec : formSections(plan.form, opt.length)) {
        PlanSection s;
        s.kind = spec.kind;
        s.number = ++numbers[spec.kind];
        s.startBar = bar;
        s.bars = spec.bars;
        s.energy = plan.form == SongForm::Loop ? spec.energy : std::clamp(spec.energy + rng.real(-0.04, 0.04), 0.0, 1.0);
        bar += s.bars;
        plan.sections.push_back(s);
    }
    const size_t sectionCount = plan.sections.size();

    // Pools per part: the genre's (or the blend genre's) patterns of the part's kind; else a stand-in
    // kind of the genre; else the kind from any genre in the meter
    const auto poolFor = [&](Part part, const std::string& genre) {
        std::vector<const MidiPattern*> pool;
        for (const MidiPattern* p : meterPool) {
            if (p->category == genre && kindFits(part, *p)) {
                pool.push_back(p);
            }
        }
        if (pool.empty()) {
            for (const MidiPattern* p : meterPool) {
                if (p->category == genre && fallbackFits(part, *p)) {
                    pool.push_back(p);
                }
            }
        }
        return pool;
    };
    const auto anyGenrePool = [&](Part part) {
        std::vector<const MidiPattern*> pool;
        for (const MidiPattern* p : meterPool) {
            if (kindFits(part, *p)) {
                pool.push_back(p);
            }
        }
        return pool;
    };
    const auto allowed = [&](Part part) { return (opt.parts & partBit(part)) != 0; };
    std::map<Part, bool> availableCache;
    const auto available = [&](Part part) {
        auto it = availableCache.find(part);
        if (it == availableCache.end()) {
            const bool ok = allowed(part) && (!poolFor(part, plan.genre).empty() || !anyGenrePool(part).empty());
            it = availableCache.emplace(part, ok).first;
        }
        return it->second;
    };

    // 5. The band
    std::vector<Part> band;
    const auto has = [&band](Part p) { return std::find(band.begin(), band.end(), p) != band.end(); };
    int target = opt.trackCount;
    if (target <= 0) {
        target = rng.range(3, 6);
        if (opt.mood == Mood::Epic) {
            target += 1;
        } else if (opt.mood == Mood::Chill || opt.mood == Mood::Dreamy) {
            target -= 1;
        }
        if (plan.form == SongForm::Loop || plan.form == SongForm::Evolving) {
            target = std::min(target, 5);
        }
    }
    target = std::clamp(target, 1, 12);

    double drumChance = profile.drumChance;
    if (opt.mood == Mood::Chill || opt.mood == Mood::Dreamy) {
        drumChance *= 0.8;
    } else if (opt.mood == Mood::Energetic || opt.mood == Mood::Epic) {
        drumChance = std::max(drumChance, 0.9);
    }
    // The core: drums, bass, harmony and a melody, each by its own odds
    const bool drums = available(Part::Drums) && (opt.trackCount > 0 ? rng.chance(std::max(drumChance, 0.6)) : rng.chance(drumChance));
    const bool bass = available(Part::Bass) && (plan.form != SongForm::Evolving || rng.chance(0.5));
    Part harmony = Part::Count;
    if (available(Part::Chords) && (!available(Part::Pad) || rng.chance(0.65))) {
        harmony = Part::Chords;
    } else if (available(Part::Pad)) {
        harmony = Part::Pad;
    }
    const bool melody = available(Part::Melody) && rng.chance(0.85);
    // Importance order, so a short band keeps what matters most
    if (harmony != Part::Count) {
        band.push_back(harmony);
    }
    if (drums) {
        band.push_back(Part::Drums);
    }
    if (melody) {
        band.push_back(Part::Melody);
    }
    if (bass) {
        band.push_back(Part::Bass);
    }
    if (static_cast<int>(band.size()) > target) {
        band.resize(target);
    }
    // Then extras, by weight
    while (static_cast<int>(band.size()) < target) {
        std::vector<std::pair<Part, double> > extras;
        const auto extra = [&](Part p, double w) {
            if (w > 0.0 && !has(p) && available(p)) {
                extras.push_back({ p, w });
            }
        };
        extra(Part::Pad, 3.0);
        extra(Part::Arp, 3.0);
        extra(Part::Chords, 2.0);
        extra(Part::Melody, 3.0);
        extra(Part::Bass, 1.5);
        extra(Part::Drums, plan.form == SongForm::Evolving ? 0.4 : 1.0);
        extra(Part::Drone, plan.form == SongForm::Evolving ? 3.0 : 0.6);
        extra(Part::Counter, has(Part::Melody) ? 1.5 : 0.0);
        extra(Part::Percussion, has(Part::Drums) && plan.form != SongForm::Evolving ? 1.2 : 0.0);
        if (extras.empty()) {
            break;
        }
        double total = 0.0;
        for (const auto& e : extras) {
            total += e.second;
        }
        double r = rng.real(0.0, total);
        Part chosen = extras.back().first;
        for (const auto& e : extras) {
            r -= e.second;
            if (r < 0.0) {
                chosen = e.first;
                break;
            }
        }
        band.push_back(chosen);
    }
    // More tracks than kinds of part (an explicit count): second layers
    std::vector<std::pair<Part, int> > members;
    for (Part p : band) {
        members.push_back({ p, 1 });
    }
    if (opt.trackCount > 0) {
        static const Part layerOrder[] = { Part::Arp, Part::Pad, Part::Percussion, Part::Counter, Part::Chords, Part::Melody, Part::Drone };
        int layer = 2;
        while (static_cast<int>(members.size()) < target && layer < 6) {
            bool added = false;
            for (Part p : layerOrder) {
                if (static_cast<int>(members.size()) >= target) {
                    break;
                }
                if (!available(p) || (p == Part::Percussion && !has(Part::Drums)) || (p == Part::Counter && !has(Part::Melody))) {
                    continue;
                }
                members.push_back({ p, has(p) ? layer : 1 });
                if (!has(p)) {
                    band.push_back(p);
                }
                added = true;
            }
            if (!added) {
                break;
            }
            ++layer;
        }
    }
    if (members.empty()) {
        plan.error = muse::trc("songgen", "Pick at least one kind of part to play.");
        return plan;
    }

    // Blend: some parts come from the second genre (at least one, if any can)
    std::set<size_t> blended;
    if (!plan.blendGenre.empty()) {
        std::vector<size_t> candidates;
        for (size_t i = 0; i < members.size(); ++i) {
            const Part p = members[i].first;
            if ((p == Part::Melody || p == Part::Arp || p == Part::Counter || p == Part::Drums || p == Part::Percussion)
                && !poolFor(p, plan.blendGenre).empty()) {
                candidates.push_back(i);
            }
        }
        for (size_t i : candidates) {
            if (rng.chance(0.5)) {
                blended.insert(i);
            }
        }
        if (blended.empty() && !candidates.empty()) {
            blended.insert(candidates[rng.below(candidates.size())]);
        }
        if (blended.empty()) {
            plan.blendGenre.clear();
        }
    }

    // 6. Patterns. Harmony first, so the others can follow its progression.
    std::vector<PartPlan> parts;
    for (size_t i = 0; i < members.size(); ++i) {
        PartPlan pp;
        pp.part = members[i].first;
        pp.layer = members[i].second;
        pp.genre = blended.count(i) ? plan.blendGenre : plan.genre;
        pp.pool = poolFor(pp.part, pp.genre);
        if (pp.pool.empty()) {
            pp.pool = anyGenrePool(pp.part);
            pp.genre.clear();
        }
        if (!pp.pool.empty()) {
            parts.push_back(std::move(pp));
        }
    }
    std::vector<size_t> pickOrder(parts.size());
    for (size_t i = 0; i < parts.size(); ++i) {
        pickOrder[i] = i;
    }
    static const Part harmonyOrder[] = { Part::Chords, Part::Pad, Part::Bass, Part::Melody, Part::Arp, Part::Counter, Part::Drone,
                                         Part::Drums, Part::Percussion };
    const auto rank = [](Part p) {
        for (size_t i = 0; i < std::size(harmonyOrder); ++i) {
            if (harmonyOrder[i] == p) {
                return static_cast<int>(i);
            }
        }
        return 99;
    };
    std::stable_sort(pickOrder.begin(), pickOrder.end(), [&](size_t a, size_t b) {
        return rank(parts[a].part) < rank(parts[b].part);
    });

    std::array<bool, 3> slotUsed { false, false, false };
    std::array<double, 3> slotEnergy { 0.45, 0.9, 0.4 };
    for (const PlanSection& s : plan.sections) {
        const int slot = slotFor(s.kind);
        if (!slotUsed[slot]) {
            slotEnergy[slot] = s.energy;
        } else {
            slotEnergy[slot] = (slotEnergy[slot] + s.energy) / 2.0;
        }
        slotUsed[slot] = true;
    }

    std::string anchorFamily;
    std::set<std::string> used;
    const MidiPattern* mainDrums = nullptr;
    for (size_t idx : pickOrder) {
        PartPlan& pp = parts[idx];
        const bool harmonic = !isDrumPart(pp.part);
        const auto scoreFor = [&](double energy) {
            return [&, energy](const MidiPattern& p) {
                if (hasTag(p, "fill")) {
                    return 0.0;
                }
                double s = 1.0;
                const double hi = (energy - 0.5) * 2.0;
                if (hasTag(p, "intense")) {
                    s += 1.2 * hi;
                }
                if (hasTag(p, "busy")) {
                    s += 0.8 * hi;
                }
                if (hasTag(p, "relaxed")) {
                    s -= 1.2 * hi;
                }
                if (hasTag(p, "sparse")) {
                    s -= 0.8 * hi;
                }
                addMoodScore(s, p, opt.mood);
                if (pp.part == Part::Counter && hasTag(p, "sparse")) {
                    s += 0.8;
                }
                if (pp.part == Part::Percussion) {
                    s += hasTag(p, "human") || hasTag(p, "sparse") ? 0.8 : 0.0;
                    if (mainDrums && p.path == mainDrums->path) {
                        return 0.0;
                    }
                }
                if (harmonic && !anchorFamily.empty() && patternFamily(p) == anchorFamily) {
                    s += 2.5;
                }
                if (!goodLoopLength(loopBarsFor(p))) {
                    s *= 0.15;
                }
                if (used.count(p.path)) {
                    s *= 0.05;
                }
                return std::max(0.05, s);
            };
        };
        // Loud slot first (it defines the part), then quiet (often the same), then contrast
        const int order[3] = { 1, 0, 2 };
        for (int slot : order) {
            if (!slotUsed[slot]) {
                continue;
            }
            const MidiPattern* chosen = nullptr;
            if (slot == 0 && pp.picks[1] && rng.chance(0.3)) {
                chosen = pp.picks[1];
            } else if (slot == 2 && rng.chance(0.5)) {
                chosen = pp.picks[0] ? pp.picks[0] : pp.picks[1];
            }
            if (!chosen) {
                chosen = pickPattern(pp.pool, rng, scoreFor(slotEnergy[slot]));
            }
            pp.picks[slot] = chosen;
            if (chosen) {
                used.insert(chosen->path);
                if (harmonic && anchorFamily.empty()) {
                    anchorFamily = patternFamily(*chosen);
                }
            }
        }
        if (pp.part == Part::Drums && pp.layer == 1) {
            mainDrums = pp.picks[1] ? pp.picks[1] : pp.picks[0];
        }
    }
    // Drop parts that found nothing
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const PartPlan& pp) {
        return !pp.picks[0] && !pp.picks[1] && !pp.picks[2];
    }), parts.end());
    if (parts.empty()) {
        plan.error = muse::trc("songgen", "No patterns fit these options. Try another genre or more parts.");
        return plan;
    }

    // A drum fill (1–2 bars) from the drums' genre, for the bar before a louder section
    const MidiPattern* fill = nullptr;
    for (const PartPlan& pp : parts) {
        if (pp.part != Part::Drums || pp.layer != 1) {
            continue;
        }
        std::vector<const MidiPattern*> fills;
        for (const MidiPattern* p : pp.pool) {
            if (hasTag(*p, "fill") && loopBarsFor(*p) <= 2) {
                fills.push_back(p);
            }
        }
        if (!fills.empty() && rng.chance(0.85)) {
            fill = fills[rng.below(fills.size())];
        }
    }

    // 7. Who plays where
    for (PartPlan& pp : parts) {
        switch (pp.part) {
        case Part::Pad: pp.threshold = rng.real(0.0, 0.35); break;
        case Part::Drone: pp.threshold = 0.0; pp.ceiling = rng.real(0.55, 0.75); break;
        case Part::Chords: pp.threshold = rng.real(0.15, 0.45); break;
        case Part::Arp: pp.threshold = rng.real(0.45, 0.8); break;
        case Part::Bass: pp.threshold = rng.real(0.3, 0.55); break;
        case Part::Drums: pp.threshold = rng.real(0.35, 0.6); break;
        case Part::Percussion: pp.threshold = rng.real(0.75, 0.92); break;
        case Part::Melody: pp.threshold = rng.real(0.4, 0.6); break;
        case Part::Counter: pp.threshold = rng.real(0.85, 0.95); break;
        case Part::Count: break;
        }
        if (pp.layer > 1) {
            pp.threshold = std::min(0.95, pp.threshold + 0.15 * (pp.layer - 1));
        }
        pp.plays.assign(sectionCount, false);
        for (size_t i = 0; i < sectionCount; ++i) {
            const PlanSection& s = plan.sections[i];
            bool plays = s.energy >= pp.threshold && s.energy <= pp.ceiling;
            if ((pp.part == Part::Melody || pp.part == Part::Counter)
                && (s.kind == SectionKind::Intro || s.kind == SectionKind::Outro || s.kind == SectionKind::Build
                    || s.kind == SectionKind::Breakdown)) {
                plays = false; // the melody rests while the song sets up and winds down
            }
            if (plays && s.energy < 0.97 && s.energy - pp.threshold < 0.15 && rng.chance(0.15)) {
                plays = false; // now and then a part sits one out
            }
            if (plan.form == SongForm::Loop) {
                plays = true;
            }
            pp.plays[i] = plays;
        }
    }
    for (PartPlan& pp : parts) {
        if (std::find(pp.plays.begin(), pp.plays.end(), true) != pp.plays.end()) {
            continue;
        }
        size_t best = 0;
        for (size_t i = 1; i < sectionCount; ++i) {
            const bool better = pp.part == Part::Drone ? plan.sections[i].energy < plan.sections[best].energy
                                : plan.sections[i].energy > plan.sections[best].energy;
            if (better) {
                best = i;
            }
        }
        pp.plays[best] = true;
    }
    for (size_t i = 0; i < sectionCount; ++i) {
        bool any = false;
        for (const PartPlan& pp : parts) {
            any = any || pp.plays[i];
        }
        if (any) {
            continue;
        }
        size_t quietest = 0;
        for (size_t k = 1; k < parts.size(); ++k) {
            const bool harmonicK = !isDrumPart(parts[k].part);
            const bool harmonicQ = !isDrumPart(parts[quietest].part);
            if ((harmonicK && !harmonicQ) || (harmonicK == harmonicQ && parts[k].threshold < parts[quietest].threshold)) {
                quietest = k;
            }
        }
        parts[quietest].plays[i] = true;
    }

    // 8. Clips
    const bool hasOutro = !plan.loops && plan.sections.back().kind == SectionKind::Outro;
    for (PartPlan& pp : parts) {
        PlanTrack track;
        track.part = pp.part;
        track.genre = pp.genre;
        for (size_t i = 0; i < sectionCount; ++i) {
            if (!pp.plays[i]) {
                continue;
            }
            const PlanSection& s = plan.sections[i];
            const int slot = slotFor(s.kind);
            const MidiPattern* p = pp.picks[slot] ? pp.picks[slot] : pp.picks[1] ? pp.picks[1] : pp.picks[0] ? pp.picks[0] : pp.picks[2];
            if (!p) {
                continue;
            }
            PlanClip clip;
            clip.section = i;
            clip.path = p->path;
            clip.label = patternLabel(*p);
            clip.patternName = p->name;
            clip.startBar = s.startBar;
            clip.bars = s.bars;
            clip.loopBars = std::min(loopBarsFor(*p), s.bars);
            clip.velocityScale = std::clamp(0.72 + 0.32 * s.energy, 0.7, 1.04) * (pp.part == Part::Percussion ? 0.9 : 1.0);
            if (opt.fades && i == 0 && !isDrumPart(pp.part) && !plan.loops) {
                clip.fadeInBars = std::min(2.0, s.bars / 2.0);
            }
            if (opt.fades && i + 1 == sectionCount && !plan.loops) {
                clip.fadeOutBars = hasOutro ? s.bars : std::min(2.0, s.bars / 2.0);
            }

            // A fill in the last bar(s), leading into a louder section where the drums play on
            const bool fillHere = fill && pp.part == Part::Drums && pp.layer == 1 && i + 1 < sectionCount && pp.plays[i + 1]
                                  && plan.sections[i + 1].energy > s.energy + 0.08 && s.bars >= 4;
            if (fillHere) {
                const int fillBars = std::max(1, loopBarsFor(*fill));
                clip.bars = s.bars - fillBars;
                clip.loopBars = std::min(clip.loopBars, clip.bars);
                PlanClip f = clip;
                f.path = fill->path;
                f.label = patternLabel(*fill);
                f.patternName = fill->name;
                f.startBar = s.startBar + clip.bars;
                f.bars = fillBars;
                f.loopBars = fillBars;
                f.fadeInBars = 0.0;
                f.fill = true;
                clip.fadeOutBars = 0.0;
                track.clips.push_back(clip);
                track.clips.push_back(f);
            } else {
                track.clips.push_back(clip);
            }
        }

        // 9. Sound
        const MidiPattern* main = pp.picks[1] ? pp.picks[1] : pp.picks[0] ? pp.picks[0] : pp.picks[2];
        const au::miditrack::PatternPreviewSound suited = au::miditrack::patternPreviewSound(*main);
        track.bank = isDrumPart(pp.part) ? au::miditrack::DRUM_KIT_BANK : suited.bank;
        track.program = isDrumPart(pp.part) && suited.bank != au::miditrack::DRUM_KIT_BANK ? 0 : suited.program;
        if (isDrumPart(pp.part)) {
            if (opt.sounds == SoundStyle::Wild || (opt.sounds == SoundStyle::Surprise && rng.chance(0.6))) {
                track.program = KITS[rng.below(std::size(KITS))];
            }
        } else if (opt.sounds == SoundStyle::Wild) {
            track.bank = 0;
            track.program = static_cast<int>(rng.below(112));
        } else if (opt.sounds == SoundStyle::Surprise && rng.chance(0.7)) {
            const std::vector<int>& pool = surprisePool(pp.part);
            track.bank = 0;
            track.program = pool[rng.below(pool.size())];
        }
        plan.tracks.push_back(std::move(track));
    }

    // Different parts on different instruments where it's easy: a second kit for percussion, and a
    // new instrument from the part's pool when two parts landed on the same one
    std::set<std::pair<int, int> > taken;
    for (PlanTrack& t : plan.tracks) {
        const std::pair<int, int> sound { t.bank, t.program };
        if (taken.count(sound)) {
            if (t.bank == au::miditrack::DRUM_KIT_BANK) {
                for (int k = 0; k < 8 && taken.count({ t.bank, t.program }); ++k) {
                    t.program = KITS[rng.below(std::size(KITS))];
                }
            } else if (opt.sounds != SoundStyle::Wild && rng.chance(0.75)) {
                const std::vector<int>& pool = surprisePool(t.part);
                for (int k = 0; k < 8 && taken.count({ t.bank, t.program }); ++k) {
                    t.program = pool[rng.below(pool.size())];
                }
            }
        }
        taken.insert({ t.bank, t.program });
    }

    // Mix and names
    std::map<Part, int> partCounts;
    double side = rng.chance(0.5) ? 1.0 : -1.0; // chords on one side, arps and the counter melody on the other
    for (PlanTrack& t : plan.tracks) {
        const MixDefault mix = mixFor(t.part);
        t.volumeDb = std::round((mix.db + rng.real(-1.0, 1.0)) * 2.0) / 2.0;
        double pan = mix.pan;
        if (t.part == Part::Chords) {
            pan *= side;
        } else if (t.part == Part::Arp || t.part == Part::Counter || t.part == Part::Percussion) {
            pan *= -side;
        } else if (t.part == Part::Melody) {
            pan *= rng.chance(0.5) ? 1.0 : -1.0;
        }
        t.pan = std::clamp(std::round(pan * 20.0) / 20.0, -1.0, 1.0);

        std::string instrument = namer ? namer(t.bank, t.program) : std::string();
        if (instrument.empty()) {
            instrument = generalMidiName(t.bank, t.program);
        }
        t.instrumentName = instrument;
        const int n = ++partCounts[t.part];
        std::string part = partName(t.part);
        if (n > 1) {
            part += " " + std::to_string(n);
        }
        t.name = part + " · " + instrument;
    }
    std::stable_sort(plan.tracks.begin(), plan.tracks.end(), [](const PlanTrack& a, const PlanTrack& b) {
        return displayOrder(a.part) < displayOrder(b.part);
    });

    // 10. Key: patterns are written in C major / A minor, and go into the key by its relative major
    bool darkAnchor = false;
    bool cheerfulAnchor = false;
    for (const PartPlan& pp : parts) {
        if (!isDrumPart(pp.part) && (pp.picks[1] || pp.picks[0])) {
            const MidiPattern& a = pp.picks[1] ? *pp.picks[1] : *pp.picks[0];
            darkAnchor = hasTag(a, "dark");
            cheerfulAnchor = hasTag(a, "cheerful");
            break;
        }
    }
    const bool projectKey = opt.key == KeyChoice::Project || (opt.key == KeyChoice::Auto && opt.useProjectMusic);
    if (opt.key == KeyChoice::Fixed) {
        plan.keyTonic = std::clamp(opt.keyTonic, 0, 11);
        plan.keyMinor = opt.keyMinor;
        plan.setKey = true;
    } else if (projectKey) {
        if (opt.project.keyTonic >= 0) {
            plan.keyTonic = opt.project.keyTonic;
            plan.keyMinor = opt.project.keyMinor;
            plan.setKey = false;
        } else {
            plan.keyTonic = 0; // a project with no key gets C major, as when a pattern is added
            plan.keyMinor = false;
            plan.setKey = true;
        }
    } else {
        double minor = profile.minorBias;
        switch (opt.mood) {
        case Mood::Dark: minor = 0.9; break;
        case Mood::Happy: minor = 0.1; break;
        case Mood::Chill:
        case Mood::Dreamy: minor = 0.45; break;
        case Mood::Epic: minor = 0.6; break;
        case Mood::Energetic: minor = 0.5; break;
        case Mood::Any: break;
        }
        minor += darkAnchor ? 0.2 : 0.0;
        minor -= cheerfulAnchor ? 0.2 : 0.0;
        plan.keyMinor = rng.chance(std::clamp(minor, 0.0, 1.0));
        plan.keyTonic = static_cast<int>(rng.below(12));
        plan.setKey = true;
    }

    plan.title = makeTitle(opt.mood, rng);
    plan.ok = true;
    return plan;
}
