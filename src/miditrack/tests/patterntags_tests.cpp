/*
* Audacity: A Digital Audio Editor
*
* daw/main: pattern tags (patterntags.h) and the pattern library index (library.json).
*/
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <QByteArray>

#include "miditrack/patterntags.h"
#include "miditrack/internal/patternindex.h"

using namespace au::miditrack;

namespace {
std::string utf8(const std::filesystem::path& p, bool generic = false)
{
    const auto u = generic ? p.generic_u8string() : p.u8string();
    return std::string(u.begin(), u.end());
}

std::set<std::string> tagSet(const std::vector<std::string>& tags)
{
    return { tags.begin(), tags.end() };
}

std::vector<PatternNote> heldChords(int bars, int velocity)
{
    std::vector<PatternNote> notes;
    for (int b = 0; b < bars; ++b) {
        for (int pitch : { 57, 60, 64 }) { // A minor
            notes.push_back({ b * 4.0, 3.9, pitch, velocity });
        }
    }
    return notes;
}
}

TEST(PatternTags, HeldChordsAreSustainedSparseEnsembleAndRelaxed)
{
    const PatternFacts facts = inferPatternTags(heldChords(4, 70), 4, false);
    EXPECT_EQ(facts.bars, 4);
    EXPECT_EQ(tagSet(facts.tags), (std::set<std::string> { "sparse", "relaxed", "sustained", "ensemble", "dark" }));
}

TEST(PatternTags, SixteenthHatsAreBusyRhythmicDrums)
{
    std::vector<PatternNote> notes;
    for (int i = 0; i < 16; ++i) {
        notes.push_back({ i * 0.25, 0.2, 42, 110 });
    }
    const PatternFacts facts = inferPatternTags(notes, 4, true);
    EXPECT_EQ(facts.bars, 1);
    EXPECT_EQ(tagSet(facts.tags), (std::set<std::string> { "busy", "intense", "rhythmic" }));
}

TEST(PatternTags, DarkOrCheerfulByTheThirdAboveTheLowestNote)
{
    // C major line: C E G E
    const std::vector<PatternNote> major { { 0, 1, 60, 90 }, { 1, 1, 64, 90 }, { 2, 1, 67, 90 }, { 3, 1, 64, 90 } };
    EXPECT_TRUE(hasPatternTag(inferPatternTags(major, 4, false).tags, patterntag::Cheerful));
    // The same notes over a low A: A minor
    std::vector<PatternNote> minor = major;
    minor.push_back({ 0, 4, 45, 90 });
    EXPECT_TRUE(hasPatternTag(inferPatternTags(minor, 4, false).tags, patterntag::Dark));
    // No third at all: no mood tag
    const std::vector<PatternNote> fifths { { 0, 1, 48, 90 }, { 1, 1, 55, 90 } };
    const auto tags = inferPatternTags(fifths, 4, false).tags;
    EXPECT_FALSE(hasPatternTag(tags, patterntag::Dark));
    EXPECT_FALSE(hasPatternTag(tags, patterntag::Cheerful));
}

TEST(PatternTags, ShortSingleNotesAreRhythmicSingle)
{
    std::vector<PatternNote> notes;
    for (int i = 0; i < 8; ++i) {
        notes.push_back({ i * 0.5, 0.25, 60 + (i % 3) * 2, 96 });
    }
    const auto tags = tagSet(inferPatternTags(notes, 4, false).tags);
    EXPECT_TRUE(tags.count("rhythmic"));
    EXPECT_TRUE(tags.count("single"));
    EXPECT_FALSE(tags.count("sustained"));
    EXPECT_FALSE(tags.count("sparse"));
    EXPECT_FALSE(tags.count("busy"));
}

TEST(PatternTags, BarsFollowTheTimeSignature)
{
    const std::vector<PatternNote> notes { { 0, 1, 60, 80 }, { 5, 1, 62, 80 } }; // ends at beat 6
    EXPECT_EQ(inferPatternTags(notes, 3, false).bars, 2);
    EXPECT_EQ(inferPatternTags(notes, 4, false).bars, 2);
    EXPECT_EQ(inferPatternTags({ { 0, 2.9, 60, 80 } }, 3, false).bars, 1);
    EXPECT_TRUE(inferPatternTags({}, 4, false).tags.empty());
}

TEST(PatternTags, RoleForKind)
{
    EXPECT_EQ(patternRoleForKind("Drums"), "drums");
    EXPECT_EQ(patternRoleForKind("Bass"), "bass");
    EXPECT_EQ(patternRoleForKind("Chords"), "keys");
    EXPECT_EQ(patternRoleForKind("Melodies"), "lead");
    EXPECT_EQ(patternRoleForKind("Arpeggios"), "arp");
    EXPECT_EQ(patternRoleForKind("Pads"), "pad");
    EXPECT_EQ(patternRoleForKind("Something"), "keys");
}

TEST(PatternIndex, ParsesEntriesAndSkipsJunk)
{
    const QByteArray json = R"({"version": 1, "patterns": [
        {"file": "Jazz/Chords/01-ballad.mid", "role": "keys", "bars": 4, "beatsPerBar": 3,
         "tags": ["relaxed", "sustained", 5, ""], "source": "generated", "sound": [0, 4]},
        {"file": "Rock/Drums/01-beat.mid", "role": "drums", "bars": 2, "tags": [], "sound": [200, 4]},
        {"role": "keys"}
    ]})";
    const auto index = parsePatternIndex(json);
    ASSERT_EQ(index.size(), 2u);
    const PatternIndexEntry& ballad = index.at(patternIndexKey("jazz\\chords\\01-BALLAD.mid"));
    EXPECT_EQ(ballad.role, "keys");
    EXPECT_EQ(ballad.bars, 4);
    EXPECT_EQ(ballad.beatsPerBar, 3);
    EXPECT_EQ(ballad.tags, (std::vector<std::string> { "relaxed", "sustained" }));
    EXPECT_EQ(ballad.soundBank, 0);
    EXPECT_EQ(ballad.soundProgram, 4);
    const PatternIndexEntry& beat = index.at("rock/drums/01-beat.mid");
    EXPECT_EQ(beat.beatsPerBar, 4);
    EXPECT_EQ(beat.soundBank, -1); // out of range

    EXPECT_TRUE(parsePatternIndex("not json").empty());
    EXPECT_TRUE(parsePatternIndex(R"({"version": 2, "patterns": [{"file": "a.mid"}]})").empty());

    MidiPattern pattern;
    pattern.category = "Jazz";
    pattern.kind = "Chords";
    applyPatternIndexEntry(pattern, ballad);
    EXPECT_EQ(pattern.bars, 4);
    EXPECT_EQ(pattern.source, "generated");
    const PatternPreviewSound sound = patternPreviewSound(pattern);
    EXPECT_EQ(sound.bank, 0);
    EXPECT_EQ(sound.program, 4);
}

//! The built-in library: every file is in library.json, and the app's rules give the same bars and
//! note-based tags as generate.py (mood and style can come from the generator's extra knowledge)
TEST(PatternIndex, BuiltinIndexMatchesTheFiles)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::u8path(DAW_TEST_PATTERN_DIR);
    std::ifstream file(root / "library.json", std::ios::binary);
    ASSERT_TRUE(file) << "run share/patterns/generate.py";
    const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const auto index = parsePatternIndex(QByteArray::fromStdString(bytes));

    const std::set<std::string> fromGenerator { "dark", "cheerful", "acoustic", "electronic", "human", "fill", "relaxed",
                                                "intense", "sparse" };
    size_t files = 0;
    std::map<std::string, size_t> tagCounts;
    for (const auto& [key, e] : index) {
        for (const std::string& t : e.tags) {
            ++tagCounts[t];
        }
    }
    // Plenty of mellow material (the user asked for it)
    EXPECT_GE(tagCounts["sustained"], 1000u);
    EXPECT_GE(tagCounts["relaxed"], 1500u);
    EXPECT_GE(tagCounts["human"], 500u);
    for (const auto& item : fs::recursive_directory_iterator(root)) {
        if (item.path().extension() != ".mid") {
            continue;
        }
        ++files;
        const std::string relative = utf8(fs::relative(item.path(), root), true);
        const auto entry = index.find(patternIndexKey(relative));
        ASSERT_NE(entry, index.end()) << relative;

        std::vector<PatternNote> notes;
        int beatsPerBar = 0;
        ASSERT_TRUE(readPatternFileNotes(utf8(item.path()), notes, beatsPerBar)) << relative;
        EXPECT_EQ(beatsPerBar, entry->second.beatsPerBar) << relative;
        const bool drums = relative.find("/Drums/") != std::string::npos;
        const PatternFacts facts = inferPatternTags(notes, beatsPerBar, drums);
        EXPECT_EQ(facts.bars, entry->second.bars) << relative;

        std::set<std::string> expected, actual;
        for (const std::string& t : entry->second.tags) {
            if (!fromGenerator.count(t)) {
                expected.insert(t);
            }
        }
        for (const std::string& t : facts.tags) {
            if (!fromGenerator.count(t)) {
                actual.insert(t);
            }
        }
        EXPECT_EQ(actual, expected) << relative;
    }
    EXPECT_EQ(files, index.size());
}

TEST(PatternSort, NumbersInNamesSortByValue)
{
    EXPECT_TRUE(naturalLess("Jazz/Drums/99-a.mid", "Jazz/Drums/100-b.mid"));
    EXPECT_FALSE(naturalLess("Jazz/Drums/100-b.mid", "Jazz/Drums/99-a.mid"));
    EXPECT_TRUE(naturalLess("a/02-x.mid", "a/10-x.mid"));
    EXPECT_TRUE(naturalLess("a/Live-funk-2.mid", "a/live-funk-10.mid"));
    EXPECT_FALSE(naturalLess("a/01-x.mid", "a/01-x.mid"));
    EXPECT_TRUE(naturalLess("a/1-x", "a/1-xy"));

    std::vector<MidiPattern> list(3);
    list[0] = { "Jazz", "Pads", "B", "/p/Jazz/Pads/01-b.mid" };
    list[1] = { "Jazz", "Drums", "A", "/p/Jazz/Drums/100-a.mid" };
    list[2] = { "Jazz", "Drums", "C", "/p/Jazz/Drums/12-c.mid" };
    sortPatterns(list);
    EXPECT_EQ(list[0].name, "C");
    EXPECT_EQ(list[1].name, "A");
    EXPECT_EQ(list[2].name, "B");
}

TEST(PatternSort, MenuPicksTheFirstOfEachKindAndSkipsLiveLoops)
{
    std::vector<MidiPattern> list;
    auto add = [&](const char* kind, const char* name, const char* source) {
        MidiPattern p { "Funk", kind, name, std::string("/p/Funk/") + kind + "/" + name + ".mid" };
        p.source = source;
        list.push_back(p);
    };
    add("Drums", "d1", "generated");
    add("Drums", "d2", "recorded");
    add("Drums", "d3", "generated");
    add("Drums", "d4", "generated");
    add("Bass", "b1", "recorded");
    add("Bass", "b2", "recorded");
    add("Pads", "p1", "generated");
    const std::vector<size_t> group { 0, 1, 2, 3, 4, 5, 6 };

    // Two made drums (the live loop skipped), the live bass loops (nothing else), one pad
    EXPECT_EQ(pickMenuPatterns(list, group, 2), (std::vector<size_t> { 0, 2, 4, 5, 6 }));
    EXPECT_EQ(pickMenuPatterns(list, group, 1), (std::vector<size_t> { 0, 4, 6 }));
    EXPECT_TRUE(pickMenuPatterns(list, {}, 4).empty());
}

// daw/main: starred patterns lead their kind's zone in a genre's menu, even ones the short pick leaves out
TEST(PatternSort, FavouritesLeadTheirKindInTheMenu)
{
    std::vector<MidiPattern> list;
    auto add = [&](const char* kind, const char* name) {
        MidiPattern p { "Funk", kind, name, std::string("/p/Funk/") + kind + "/" + name + ".mid" };
        p.source = "generated";
        list.push_back(p);
    };
    add("Drums", "d1");
    add("Drums", "d2");
    add("Drums", "d3");
    add("Drums", "d4");
    add("Bass", "b1");
    add("Bass", "b2");
    const std::vector<size_t> group { 0, 1, 2, 3, 4, 5 };

    auto none = [](size_t) { return false; };
    EXPECT_EQ(pickMenuPatternsWithFavourites(list, group, 2, none), pickMenuPatterns(list, group, 2));

    // d4 (not in the pick of 2) and d2 lead the drums, in list order; b2 leads the bass; no repeats
    auto fav = [](size_t i) { return i == 3 || i == 1 || i == 5; };
    EXPECT_EQ(pickMenuPatternsWithFavourites(list, group, 2, fav), (std::vector<size_t> { 1, 3, 0, 5, 4 }));
}

TEST(SoundFavourites, KeysRoundTripAndJunkIsRefused)
{
    const std::string key = soundFavouriteKey("VSCO-Strings.sf3", 0, 48, "String Section | Soft");
    EXPECT_EQ(key, "sound:vsco-strings.sf3|0|48|String Section | Soft");
    const auto f = parseSoundFavouriteKey(key);
    ASSERT_TRUE(f.has_value());
    EXPECT_EQ(f->soundFontFileName, "vsco-strings.sf3");
    EXPECT_EQ(f->bank, 0);
    EXPECT_EQ(f->program, 48);
    EXPECT_EQ(f->name, "String Section | Soft");

    EXPECT_EQ(parseSoundFavouriteKey(soundFavouriteKey("GeneralUser-GS.sf2", 128, 25, "TR-808"))->bank, 128);
    EXPECT_EQ(soundFontFavouriteKey("GeneralUser-GS.sf2"), "soundfont:generaluser-gs.sf2");
    for (const char* junk : { "funk/drums/01-a.mid", "soundfont:x.sf2", "sound:", "sound:a.sf2|0|", "sound:a.sf2|x|1|n",
                              "sound:a.sf2|0|200|n", "sound:|0|1|n", "sound:a.sf2|1a|2|n" }) {
        EXPECT_FALSE(parseSoundFavouriteKey(junk).has_value()) << junk;
    }
}
