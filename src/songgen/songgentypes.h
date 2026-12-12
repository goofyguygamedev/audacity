/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator: the options of the "Create random song" panel and the plan it makes
* (sections, tracks, which pattern plays where). Pure data; see songplanner.h. ADR-0023.
*/
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace au::songgen {
enum class Mood {
    Any = 0,
    Chill,
    Happy,
    Dark,
    Epic,
    Dreamy,
    Energetic,
};

//! The shape of the song: which sections, in which order
enum class SongForm {
    Auto = 0,      //!< the genre's usual one
    VerseChorus,   //!< intro, verses, choruses, a bridge, outro
    BuildAndDrop,  //!< intro, build, drop, breakdown, build, drop, outro
    BeatTape,      //!< intro, long verses, hooks, outro (hip-hop, lo-fi)
    Evolving,      //!< layers come and go through themes A, B, a climax and a coda (ambient, classical)
    GameLoop,      //!< intro then A/B parts with no ending, so it can loop (video games)
    Jam,           //!< head, solos, head (jazz, blues)
    Loop,          //!< one section, everything playing
};

enum class SongLength {
    Short = 0,  //!< about a minute
    Medium,     //!< two or three minutes
    Long,       //!< four or more
};

//! How instruments are chosen
enum class SoundStyle {
    Genre = 0,  //!< what suits each pattern in its genre (as previews play them)
    Surprise,   //!< unusual but sensible choices for each part
    Wild,       //!< any General MIDI instrument, any drum kit
};

enum class KeyChoice {
    Auto = 0,   //!< random, minor or major by mood and genre
    Project,    //!< the project's key (C major when it has none)
    Fixed,      //!< keyTonic / keyMinor
};

//! What a track plays
enum class Part {
    Drums = 0,
    Percussion, //!< a second, lighter groove in the loudest sections
    Bass,
    Chords,
    Pad,
    Melody,
    Counter,    //!< a second melody in the loudest sections
    Arp,
    Drone,
    Count
};

constexpr unsigned partBit(Part p) { return 1u << static_cast<unsigned>(p); }
constexpr unsigned ALL_PARTS = (1u << static_cast<unsigned>(Part::Count)) - 1;

enum class SectionKind {
    Intro = 0,
    Verse,
    PreChorus,
    Chorus,
    Bridge,
    Build,
    Drop,
    Breakdown,
    Hook,
    Head,
    Solo,
    ThemeA,
    ThemeB,
    Climax,
    Loop,
    Outro,
};

//! The project's tempo, time signature and key when planning
struct ProjectMusic {
    double tempo = 120.0;
    int beatsPerBar = 4;
    int beatUnit = 4;
    int keyTonic = -1; //!< -1 = no key
    bool keyMinor = false;
    bool hasTracks = false;
};

struct SongOptions {
    std::string genre;        //!< "" = pick one
    std::string blendGenre;   //!< "" = none, "*" = a random second genre for some parts
    Mood mood = Mood::Any;
    SongForm form = SongForm::Auto;
    SongLength length = SongLength::Medium;
    double tempo = 0.0;       //!< 0 = the genre's range
    KeyChoice key = KeyChoice::Auto;
    int keyTonic = 0;
    bool keyMinor = false;
    int trackCount = 0;       //!< 0 = auto; else 1..12
    unsigned parts = ALL_PARTS; //!< which parts may be used (partBit)
    SoundStyle sounds = SoundStyle::Genre;
    bool humanize = true;
    bool fades = true;
    bool sectionLabels = true;
    bool useProjectMusic = false; //!< keep the project's tempo and time signature (and key, unless Fixed)
    bool startAtPlayPosition = false;
    uint64_t seed = 1;
    ProjectMusic project;
};

struct PlanSection {
    SectionKind kind = SectionKind::Verse;
    int number = 1;      //!< 2 for the second verse, …
    int startBar = 0;
    int bars = 8;
    double energy = 0.5; //!< 0..1
};

struct PlanClip {
    size_t section = 0;       //!< index into SongPlan::sections
    std::string path;         //!< pattern file
    std::string label;        //!< "Genre › Kind › Name"
    std::string patternName;
    int startBar = 0;
    int bars = 1;
    int loopBars = 1;
    double velocityScale = 1.0;
    double fadeInBars = 0.0;
    double fadeOutBars = 0.0;
    bool fill = false;        //!< a drum fill leading into the next section
};

struct PlanTrack {
    Part part = Part::Melody;
    std::string name;            //!< e.g. "Lead · Flute"
    std::string instrumentName;
    int bank = 0;                //!< 128 = drum kits
    int program = 0;
    double volumeDb = 0.0;
    double pan = 0.0;
    std::string genre;           //!< where its patterns come from (the blend genre for some parts)
    std::vector<PlanClip> clips;
};

struct SongPlan {
    bool ok = false;
    std::string error;
    uint64_t seed = 0;
    std::string title;
    std::string genre;
    std::string blendGenre;
    Mood mood = Mood::Any;
    SongForm form = SongForm::VerseChorus;
    double tempo = 120.0;
    int beatsPerBar = 4;
    int beatUnit = 4;
    int keyTonic = 0;
    bool keyMinor = false;
    bool setTempo = false;  //!< the song sets the project's tempo and time signature
    bool setKey = false;    //!< the song sets the project key
    bool loops = false;     //!< made to loop (no ending)
    std::vector<PlanSection> sections;
    std::vector<PlanTrack> tracks;

    int totalBars() const { return sections.empty() ? 0 : sections.back().startBar + sections.back().bars; }
    double barSeconds() const { return 60.0 / (tempo > 0.0 ? tempo : 120.0) * 4.0 / (beatUnit > 0 ? beatUnit : 4) * beatsPerBar; }
    double seconds() const { return totalBars() * barSeconds(); }
};

// Names for the UI (translated)
std::string moodName(Mood mood);
std::string formName(SongForm form);
std::string lengthName(SongLength length);
std::string soundStyleName(SoundStyle style);
std::string partName(Part part);
std::string sectionName(SectionKind kind);
//! "Verse 2"; sections that come once have no number
std::string sectionLabel(const SongPlan& plan, const PlanSection& section);
//! "C♯ minor"
std::string keyName(int tonic, bool minor);
}
