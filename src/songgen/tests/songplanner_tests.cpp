/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator: the planner, on a small made-up library and on the real one
*/
#include <gtest/gtest.h>

#include <map>
#include <set>

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "miditrack/newsong.h"
#include "songgen/songplanner.h"

using namespace au::songgen;
using au::miditrack::MidiPattern;

namespace {
MidiPattern pattern(const std::string& genre, const std::string& kind, const std::string& name, int bars,
                    std::vector<std::string> tags, int beatsPerBar = 4)
{
    MidiPattern p;
    p.category = genre;
    p.kind = kind;
    p.name = name;
    p.path = "/lib/" + genre + "/" + kind + "/" + name + ".mid";
    p.bars = bars;
    p.beatsPerBar = beatsPerBar;
    p.tags = std::move(tags);
    p.source = "generated";
    return p;
}

//! Two genres with every kind, progressions "sunny road" and "night rain", fills, a 3/4 genre
std::vector<MidiPattern> testLibrary()
{
    std::vector<MidiPattern> lib;
    const std::string g = "Test Pop";
    lib.push_back(pattern(g, "Drums", "Pop beat", 2, { "busy", "intense", "rhythmic" }));
    lib.push_back(pattern(g, "Drums", "Pop beat soft", 2, { "sparse", "relaxed", "rhythmic" }));
    lib.push_back(pattern(g, "Drums", "Pop beat ride", 1, { "busy", "rhythmic" }));
    lib.push_back(pattern(g, "Drums", "Pop beat fill", 1, { "busy", "intense", "fill" }));
    lib.push_back(pattern(g, "Drums", "Live pop 1", 2, { "busy", "human" }));
    lib.push_back(pattern(g, "Bass", "Sunny road pop bass", 4, { "rhythmic", "cheerful" }));
    lib.push_back(pattern(g, "Bass", "Night rain held bass", 4, { "sustained", "dark" }));
    lib.push_back(pattern(g, "Chords", "Sunny road stabs", 4, { "rhythmic", "cheerful", "ensemble" }));
    lib.push_back(pattern(g, "Chords", "Night rain held", 4, { "sustained", "dark", "ensemble" }));
    lib.push_back(pattern(g, "Pads", "Sunny road warm pad", 4, { "sustained", "relaxed" }));
    lib.push_back(pattern(g, "Pads", "Night rain swell", 8, { "sustained", "dark" }));
    lib.push_back(pattern(g, "Melodies", "Sunny road melody", 4, { "single", "cheerful" }));
    lib.push_back(pattern(g, "Melodies", "Night rain song", 4, { "single", "dark", "sparse" }));
    lib.push_back(pattern(g, "Arpeggios", "Sunny road ringing", 5, { "sustained", "single" }));
    lib.push_back(pattern(g, "Arpeggios", "Night rain cascade", 4, { "busy", "single" }));
    lib.push_back(pattern(g, "Drones", "Low hum drone", 8, { "sustained", "relaxed" }));

    const std::string w = "Test Waltz";
    lib.push_back(pattern(w, "Drums", "Waltz brush", 1, { "relaxed" }, 3));
    lib.push_back(pattern(w, "Bass", "Old town waltz bass", 4, { "relaxed" }, 3));
    lib.push_back(pattern(w, "Chords", "Old town oom pah pah", 4, { "relaxed", "cheerful" }, 3));
    lib.push_back(pattern(w, "Melodies", "Old town tune", 4, { "cheerful" }, 3));
    lib.push_back(pattern(w, "Pads", "Old town held", 4, { "sustained" }, 3));
    lib.push_back(pattern(w, "Arpeggios", "Old town music box", 4, { "single" }, 3));
    return lib;
}

SongOptions options(uint64_t seed)
{
    SongOptions o;
    o.seed = seed;
    o.genre = "Test Pop";
    return o;
}

//! What every plan must hold
void expectSound(const SongPlan& plan, const std::string& context)
{
    SCOPED_TRACE(context);
    ASSERT_TRUE(plan.ok) << plan.error;
    ASSERT_FALSE(plan.sections.empty());
    ASSERT_FALSE(plan.tracks.empty());
    EXPECT_FALSE(plan.title.empty());
    EXPECT_GE(plan.tempo, 30.0);
    EXPECT_LE(plan.tempo, 300.0);
    EXPECT_GE(plan.keyTonic, 0);
    EXPECT_LE(plan.keyTonic, 11);

    int bar = 0;
    for (const PlanSection& s : plan.sections) {
        EXPECT_EQ(s.startBar, bar);
        EXPECT_GT(s.bars, 0);
        EXPECT_GE(s.energy, 0.0);
        EXPECT_LE(s.energy, 1.0);
        bar += s.bars;
    }
    std::vector<int> playing(plan.sections.size(), 0);
    for (const PlanTrack& t : plan.tracks) {
        EXPECT_FALSE(t.clips.empty()) << t.name;
        EXPECT_FALSE(t.name.empty());
        EXPECT_GE(t.pan, -1.0);
        EXPECT_LE(t.pan, 1.0);
        const bool drums = t.part == Part::Drums || t.part == Part::Percussion;
        EXPECT_EQ(t.bank == 128, drums) << t.name;
        EXPECT_GE(t.program, 0);
        EXPECT_LE(t.program, 127);
        int lastEnd = -1;
        for (const PlanClip& c : t.clips) {
            ASSERT_LT(c.section, plan.sections.size());
            const PlanSection& s = plan.sections[c.section];
            EXPECT_GE(c.startBar, s.startBar);
            EXPECT_LE(c.startBar + c.bars, s.startBar + s.bars);
            EXPECT_GE(c.startBar, lastEnd) << "clips of a track overlap";
            lastEnd = c.startBar + c.bars;
            EXPECT_GE(c.loopBars, 1);
            EXPECT_LE(c.loopBars, c.bars);
            EXPECT_FALSE(c.path.empty());
            EXPECT_GT(c.velocityScale, 0.5);
            EXPECT_LE(c.velocityScale, 1.1);
            EXPECT_LE(c.fadeInBars + c.fadeOutBars, c.bars + 1e-9);
            playing[c.section]++;
        }
    }
    for (size_t i = 0; i < playing.size(); ++i) {
        EXPECT_GT(playing[i], 0) << "nothing plays in section " << i;
    }
}

std::vector<MidiPattern> realLibrary()
{
    const QString dir = QString::fromUtf8(DAW_TEST_PATTERN_DIR);
    QFile file(dir + "/library.json");
    std::vector<MidiPattern> lib;
    if (!file.open(QIODevice::ReadOnly)) {
        return lib;
    }
    const QJsonArray items = QJsonDocument::fromJson(file.readAll()).object().value("patterns").toArray();
    for (const QJsonValue& v : items) {
        const QJsonObject o = v.toObject();
        const std::string rel = o.value("file").toString().toStdString();
        const auto slash = rel.find_last_of('/');
        const auto [genre, kind] = au::miditrack::splitPatternFolder(rel.substr(0, slash));
        MidiPattern p;
        p.category = genre;
        p.kind = kind;
        p.name = au::miditrack::patternDisplayName(rel.substr(slash + 1));
        p.path = (dir + "/").toStdString() + rel;
        p.role = o.value("role").toString().toStdString();
        p.bars = o.value("bars").toInt();
        p.beatsPerBar = o.value("beatsPerBar").toInt(4);
        p.source = o.value("source").toString().toStdString();
        for (const QJsonValue& t : o.value("tags").toArray()) {
            p.tags.push_back(t.toString().toStdString());
        }
        const QJsonArray sound = o.value("sound").toArray();
        if (sound.size() == 2) {
            p.soundBank = sound.at(0).toInt();
            p.soundProgram = sound.at(1).toInt();
        }
        lib.push_back(std::move(p));
    }
    au::miditrack::sortPatterns(lib);
    return lib;
}
}

TEST(SongRandom, SameSeedSameNumbersAndRangesHold)
{
    SongRandom a(42);
    SongRandom b(42);
    SongRandom c(43);
    bool differs = false;
    for (int i = 0; i < 1000; ++i) {
        const uint64_t x = a.next();
        EXPECT_EQ(x, b.next());
        differs = differs || x != c.next();
        const size_t below = a.below(7);
        b.below(7);
        EXPECT_LT(below, 7u);
        const double r = a.real(2.0, 3.0);
        b.real(2.0, 3.0);
        EXPECT_GE(r, 2.0);
        EXPECT_LT(r, 3.0);
        const int range = a.range(-2, 2);
        b.range(-2, 2);
        EXPECT_GE(range, -2);
        EXPECT_LE(range, 2);
    }
    EXPECT_TRUE(differs);
    EXPECT_EQ(SongRandom(5).below(0), 0u);
    EXPECT_NE(mixSeed(0), 0u);
    EXPECT_NE(mixSeed(1), mixSeed(2));
}

TEST(SongPlanner, LoopLengthsAndFamilies)
{
    EXPECT_EQ(loopBarsFor(pattern("G", "Arpeggios", "A b c", 5, {})), 4);
    EXPECT_EQ(loopBarsFor(pattern("G", "Pads", "A b c", 9, {})), 8);
    EXPECT_EQ(loopBarsFor(pattern("G", "Drums", "A b c", 2, {})), 2);
    EXPECT_EQ(loopBarsFor(pattern("G", "Drums", "A b c", 0, {})), 4); // not known: a common length
    EXPECT_EQ(patternFamily(pattern("G", "Chords", "Lagos sun afro stabs", 4, {})), "lagos sun");
    EXPECT_EQ(patternFamily(pattern("G", "Bass", "Lagos sun trap 808", 4, {})), "lagos sun");
    EXPECT_EQ(patternFamily(pattern("G", "Drums", "Funk groove", 4, {})), ""); // a whole name, no progression
    EXPECT_EQ(patternFamily(pattern("G", "Drums", "Live funk 12", 2, {})), "");
    EXPECT_EQ(generalMidiName(0, 73), "Flute");
    EXPECT_EQ(generalMidiName(128, 25), "TR-808 Kit");
}

TEST(SongPlanner, SameOptionsSameSongAndSeedsChangeIt)
{
    const auto lib = testLibrary();
    const SongPlan a = planSong(lib, options(7));
    const SongPlan b = planSong(lib, options(7));
    expectSound(a, "seed 7");
    ASSERT_EQ(a.tracks.size(), b.tracks.size());
    EXPECT_EQ(a.title, b.title);
    EXPECT_EQ(a.tempo, b.tempo);
    EXPECT_EQ(a.keyTonic, b.keyTonic);
    for (size_t i = 0; i < a.tracks.size(); ++i) {
        EXPECT_EQ(a.tracks[i].name, b.tracks[i].name);
        ASSERT_EQ(a.tracks[i].clips.size(), b.tracks[i].clips.size());
        for (size_t k = 0; k < a.tracks[i].clips.size(); ++k) {
            EXPECT_EQ(a.tracks[i].clips[k].path, b.tracks[i].clips[k].path);
        }
    }
    std::set<std::string> titles;
    std::set<double> tempos;
    for (uint64_t seed = 1; seed <= 30; ++seed) {
        const SongPlan p = planSong(lib, options(seed));
        expectSound(p, "seed " + std::to_string(seed));
        titles.insert(p.title);
        tempos.insert(p.tempo);
    }
    EXPECT_GT(titles.size(), 20u);
    EXPECT_GT(tempos.size(), 8u);
}

TEST(SongPlanner, ShapesLengthsAndTheLoudestSections)
{
    const auto lib = testLibrary();
    for (int form = 1; form <= static_cast<int>(SongForm::Loop); ++form) {
        for (int length = 0; length <= 2; ++length) {
            for (uint64_t seed = 1; seed <= 6; ++seed) {
                SongOptions o = options(seed);
                o.form = static_cast<SongForm>(form);
                o.length = static_cast<SongLength>(length);
                const SongPlan p = planSong(lib, o);
                expectSound(p, "form " + std::to_string(form) + " length " + std::to_string(length) + " seed " + std::to_string(seed));
                EXPECT_EQ(p.form, o.form);
            }
        }
    }
    // Longer settings make longer songs
    SongOptions o = options(3);
    o.form = SongForm::VerseChorus;
    o.length = SongLength::Short;
    const int shortBars = planSong(lib, o).totalBars();
    o.length = SongLength::Long;
    EXPECT_GT(planSong(lib, o).totalBars(), shortBars);

    // A loop is one section and everything plays in it
    o.form = SongForm::Loop;
    o.length = SongLength::Medium;
    const SongPlan loop = planSong(lib, o);
    ASSERT_EQ(loop.sections.size(), 1u);
    EXPECT_EQ(loop.totalBars(), 8);
    for (const PlanTrack& t : loop.tracks) {
        EXPECT_FALSE(t.clips.empty());
    }

    // A game loop has no ending: no fade-out
    o.form = SongForm::GameLoop;
    const SongPlan game = planSong(lib, o);
    EXPECT_TRUE(game.loops);
    for (const PlanTrack& t : game.tracks) {
        for (const PlanClip& c : t.clips) {
            EXPECT_EQ(c.fadeOutBars, 0.0);
        }
    }
}

TEST(SongPlanner, TrackCountsPartsAndLayers)
{
    const auto lib = testLibrary();
    for (int count = 1; count <= 12; ++count) {
        SongOptions o = options(11);
        o.trackCount = count;
        const SongPlan p = planSong(lib, o);
        expectSound(p, "count " + std::to_string(count));
        EXPECT_EQ(static_cast<int>(p.tracks.size()), std::min(count, 12)) << "count " << count;
    }
    // Only drums allowed: only drum tracks
    SongOptions o = options(4);
    o.parts = partBit(Part::Drums);
    o.trackCount = 1;
    const SongPlan drums = planSong(lib, o);
    expectSound(drums, "drums only");
    ASSERT_EQ(drums.tracks.size(), 1u);
    EXPECT_EQ(drums.tracks[0].part, Part::Drums);
    // Nothing allowed
    o.parts = 0;
    const SongPlan none = planSong(lib, o);
    EXPECT_FALSE(none.ok);
    EXPECT_FALSE(none.error.empty());
    // Track names say what they play and don't repeat
    o = options(9);
    o.trackCount = 10;
    std::set<std::string> names;
    for (const PlanTrack& t : planSong(lib, o).tracks) {
        EXPECT_TRUE(names.insert(t.name).second) << t.name;
    }
}

TEST(SongPlanner, DrumFillsLeadIntoLouderSections)
{
    const auto lib = testLibrary();
    int fills = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        SongOptions o = options(seed);
        o.form = SongForm::VerseChorus;
        o.parts = partBit(Part::Drums) | partBit(Part::Chords);
        o.trackCount = 2;
        const SongPlan p = planSong(lib, o);
        expectSound(p, "seed " + std::to_string(seed));
        for (const PlanTrack& t : p.tracks) {
            for (const PlanClip& c : t.clips) {
                if (!c.fill) {
                    continue;
                }
                ++fills;
                const PlanSection& s = p.sections[c.section];
                EXPECT_EQ(c.startBar + c.bars, s.startBar + s.bars) << "a fill ends its section";
                ASSERT_LT(c.section + 1, p.sections.size());
                EXPECT_GT(p.sections[c.section + 1].energy, s.energy);
                EXPECT_NE(c.path.find("fill"), std::string::npos);
            }
        }
    }
    EXPECT_GT(fills, 10);
}

TEST(SongPlanner, HarmonyFollowsOneProgression)
{
    const auto lib = testLibrary();
    int agree = 0;
    int pairs = 0;
    for (uint64_t seed = 1; seed <= 60; ++seed) {
        SongOptions o = options(seed);
        o.parts = partBit(Part::Chords) | partBit(Part::Bass) | partBit(Part::Melody);
        o.trackCount = 3;
        o.form = SongForm::Loop;
        const SongPlan p = planSong(lib, o);
        expectSound(p, "seed " + std::to_string(seed));
        std::string chords;
        std::vector<std::string> others;
        for (const PlanTrack& t : p.tracks) {
            const std::string name = t.clips.front().patternName;
            MidiPattern probe;
            probe.name = name;
            (t.part == Part::Chords ? chords : others.emplace_back()) = patternFamily(probe);
        }
        for (const std::string& f : others) {
            ++pairs;
            agree += f == chords ? 1 : 0;
        }
    }
    ASSERT_GT(pairs, 0);
    EXPECT_GT(agree * 100 / pairs, 70) << agree << " of " << pairs;
}

TEST(SongPlanner, MeterTempoAndKeyChoices)
{
    const auto lib = testLibrary();
    SongOptions o = options(2);
    o.genre = "Test Waltz";
    const SongPlan waltz = planSong(lib, o);
    expectSound(waltz, "waltz");
    EXPECT_EQ(waltz.beatsPerBar, 3);

    // The project's music: its tempo and meter, its key, nothing set
    o = options(2);
    o.useProjectMusic = true;
    o.project.tempo = 97.0;
    o.project.beatsPerBar = 4;
    o.project.keyTonic = 2;
    o.project.keyMinor = true;
    const SongPlan kept = planSong(lib, o);
    expectSound(kept, "project music");
    EXPECT_EQ(kept.tempo, 97.0);
    EXPECT_FALSE(kept.setTempo);
    EXPECT_FALSE(kept.setKey);
    EXPECT_EQ(kept.keyTonic, 2);
    EXPECT_TRUE(kept.keyMinor);
    // … with no project key, C major is named
    o.project.keyTonic = -1;
    const SongPlan named = planSong(lib, o);
    EXPECT_TRUE(named.setKey);
    EXPECT_EQ(named.keyTonic, 0);
    EXPECT_FALSE(named.keyMinor);
    // A meter with no patterns
    o.project.beatsPerBar = 7;
    const SongPlan seven = planSong(lib, o);
    EXPECT_FALSE(seven.ok);
    EXPECT_FALSE(seven.error.empty());

    // A fixed tempo and key
    o = options(5);
    o.tempo = 133.0;
    o.key = KeyChoice::Fixed;
    o.keyTonic = 9;
    o.keyMinor = true;
    const SongPlan fixed = planSong(lib, o);
    EXPECT_EQ(fixed.tempo, 133.0);
    EXPECT_TRUE(fixed.setTempo);
    EXPECT_TRUE(fixed.setKey);
    EXPECT_EQ(fixed.keyTonic, 9);
    EXPECT_TRUE(fixed.keyMinor);

    // Dark songs are mostly minor, happy ones mostly major
    int darkMinor = 0;
    int happyMinor = 0;
    for (uint64_t seed = 1; seed <= 50; ++seed) {
        SongOptions d = options(seed);
        d.mood = Mood::Dark;
        darkMinor += planSong(lib, d).keyMinor ? 1 : 0;
        d.mood = Mood::Happy;
        happyMinor += planSong(lib, d).keyMinor ? 1 : 0;
    }
    EXPECT_GT(darkMinor, 35);
    EXPECT_LT(happyMinor, 15);
}

TEST(SongPlanner, SoundStylesAndBlends)
{
    const auto lib = testLibrary();
    std::set<int> wildPrograms;
    for (uint64_t seed = 1; seed <= 30; ++seed) {
        SongOptions o = options(seed);
        o.sounds = SoundStyle::Wild;
        o.trackCount = 6;
        const SongPlan p = planSong(lib, o);
        expectSound(p, "wild " + std::to_string(seed));
        for (const PlanTrack& t : p.tracks) {
            if (t.bank != 128) {
                wildPrograms.insert(t.program);
                EXPECT_LT(t.program, 112); // no sound effects
            }
        }
        o.sounds = SoundStyle::Surprise;
        expectSound(planSong(lib, o), "surprise " + std::to_string(seed));
    }
    EXPECT_GT(wildPrograms.size(), 30u);

    // A named instrument namer wins over General MIDI names
    const SongPlan named = planSong(lib, options(3), [](int, int) { return std::string("Kazoo"); });
    for (const PlanTrack& t : named.tracks) {
        EXPECT_EQ(t.instrumentName, "Kazoo");
    }

    // A blend takes some parts from the other genre (in its meter, which here is 4/4 vs 3/4: none fit)
    SongOptions o = options(8);
    o.blendGenre = "*";
    const SongPlan blend = planSong(lib, o);
    expectSound(blend, "blend");
}

TEST(SongPlanner, TrueRandomOptionsAlwaysMakeASong)
{
    const auto lib = testLibrary();
    const auto genres = songGenres(lib);
    ASSERT_EQ(genres.size(), 2u);
    for (uint64_t seed = 1; seed <= 200; ++seed) {
        const SongOptions o = randomOptions(seed, genres);
        EXPECT_GE(o.trackCount, 2);
        EXPECT_LE(o.trackCount, 8);
        expectSound(planSong(lib, o), "random " + std::to_string(seed));
    }
    EXPECT_FALSE(planSong({}, options(1)).ok);
}

TEST(SongPlanner, RealLibraryEveryGenreMakesSongs)
{
    const auto lib = realLibrary();
    if (lib.empty()) {
        GTEST_SKIP() << "share/patterns/library.json not found";
    }
    const auto genres = songGenres(lib);
    EXPECT_GE(genres.size(), 25u);
    std::map<std::string, int> fileChecks;
    for (const std::string& genre : genres) {
        for (uint64_t seed = 1; seed <= 8; ++seed) {
            SongOptions o;
            o.seed = seed * 7919 + genre.size();
            o.genre = genre;
            o.form = seed % 3 == 0 ? static_cast<SongForm>(1 + seed % 7) : SongForm::Auto;
            o.length = static_cast<SongLength>(seed % 3);
            o.mood = static_cast<Mood>(seed % 7);
            o.trackCount = seed % 2 ? 0 : static_cast<int>(2 + seed);
            const SongPlan p = planSong(lib, o);
            expectSound(p, genre + " seed " + std::to_string(seed));
            EXPECT_EQ(p.genre, genre);
            for (const PlanTrack& t : p.tracks) {
                for (const PlanClip& c : t.clips) {
                    if (fileChecks[c.path]++ == 0) {
                        EXPECT_TRUE(QFileInfo::exists(QString::fromStdString(c.path))) << c.path;
                    }
                }
            }
        }
    }
    for (uint64_t seed = 1; seed <= 150; ++seed) {
        expectSound(planSong(lib, randomOptions(seed, genres)), "true random " + std::to_string(seed));
    }
}

TEST(NewSongNotes, ClipsRepeatTheirLoopAndCutAtTheEnd)
{
    using au::miditrack::MidiNote;
    using au::miditrack::MidiNotes;
    const double bar = 2.0;
    // A 2-bar loop (4 s): a short note, a note ringing past the loop, and a tail note past it (left out)
    const MidiNotes pattern { { 0.0, 0.5, 60, 100 }, { 3.0, 2.0, 64, 100 }, { 4.5, 0.5, 67, 100 } };
    au::miditrack::NewSongClip clip;
    clip.bars = 5; // 10 s: loops start at 0, 4 and 8, the last one cut
    clip.loopBars = 2;
    clip.velocityScale = 0.5;
    const MidiNotes notes = au::miditrack::repeatClipNotes(pattern, clip, bar);
    ASSERT_EQ(notes.size(), 5u);
    const double starts[] = { 0.0, 3.0, 4.0, 7.0, 8.0 };
    for (size_t i = 0; i < notes.size(); ++i) {
        EXPECT_DOUBLE_EQ(notes[i].startTime, starts[i]);
        EXPECT_EQ(notes[i].velocity, 50);
        EXPECT_LE(notes[i].startTime + notes[i].duration, 10.0 + 1e-9);
        EXPECT_NE(notes[i].pitch, 67);
    }
    EXPECT_DOUBLE_EQ(notes[3].duration, 2.0); // rings into the next loop

    clip.bars = 4;
    clip.loopBars = 4; // a loop longer than its notes: no copies
    EXPECT_EQ(au::miditrack::repeatClipNotes(pattern, clip, bar).size(), 3u);
}

TEST(NewSongNotes, NotesOfOnePitchNeverOverlap)
{
    using au::miditrack::MidiNotes;
    const MidiNotes notes { { 0.0, 3.0, 60, 90 }, { 2.0, 1.0, 60, 80 }, { 2.0, 0.5, 60, 110 }, { 1.0, 5.0, 64, 70 } };
    const MidiNotes clean = au::miditrack::untangleSamePitch(notes);
    ASSERT_EQ(clean.size(), 3u);
    // Sorted by start; the C at 0 ends before the next C; the two Cs at 2 became one, the louder
    EXPECT_DOUBLE_EQ(clean[0].startTime, 0.0);
    EXPECT_LT(clean[0].duration, 2.0);
    EXPECT_GT(clean[0].duration, 1.9);
    EXPECT_EQ(clean[1].pitch, 64);
    EXPECT_DOUBLE_EQ(clean[1].duration, 5.0);
    EXPECT_DOUBLE_EQ(clean[2].startTime, 2.0);
    EXPECT_EQ(clean[2].velocity, 110);
    EXPECT_DOUBLE_EQ(clean[2].duration, 1.0);
}
