/*
* Audacity: A Digital Audio Editor
*
* daw/main: tests for the SoundFont and pattern library helpers.
*/
#include <gtest/gtest.h>

#include <algorithm>

#include "miditrack/midilibrarytypes.h"

using namespace au::miditrack;

namespace {
const std::vector<SoundFontFile> LIBRARY {
    { "FluidR3_GM.sf2", "C:/app/soundfonts/FluidR3_GM.sf2" },
    { "GeneralUser-GS.sf2", "C:/app/soundfonts/GeneralUser-GS.sf2" },
    { "Mine.sf3", "C:/user/SoundFonts/Mine.sf3" },
};
}

TEST(MidiLibrary, RecognisesSoundFontFiles)
{
    EXPECT_TRUE(isSoundFontFileName("a.sf2"));
    EXPECT_TRUE(isSoundFontFileName("B.SF3"));
    EXPECT_FALSE(isSoundFontFileName("readme.txt"));
    EXPECT_FALSE(isSoundFontFileName(".sf2"));
}

TEST(MidiLibrary, DefaultPrefersGeneralUser)
{
    EXPECT_EQ(chooseDefaultSoundFont(LIBRARY, ""), "C:/app/soundfonts/GeneralUser-GS.sf2");
}

TEST(MidiLibrary, DefaultHonoursTheUsersChoice)
{
    EXPECT_EQ(chooseDefaultSoundFont(LIBRARY, "mine.sf3"), "C:/user/SoundFonts/Mine.sf3");
    // A choice that was removed falls back to the preferred one
    EXPECT_EQ(chooseDefaultSoundFont(LIBRARY, "Gone.sf2"), "C:/app/soundfonts/GeneralUser-GS.sf2");
}

TEST(MidiLibrary, DefaultWithoutPreferredFontsUsesTheFirst)
{
    const std::vector<SoundFontFile> only { { "Mine.sf3", "C:/user/SoundFonts/Mine.sf3" } };
    EXPECT_EQ(chooseDefaultSoundFont(only, ""), "C:/user/SoundFonts/Mine.sf3");
    EXPECT_EQ(chooseDefaultSoundFont({}, ""), "");
}

TEST(MidiLibrary, DefaultSkipsTheBuiltInDrumKits)
{
    // daw/main: the shipped synth drum kits come first alphabetically, but melodic tracks need another font
    const std::vector<SoundFontFile> fonts { { "Synth-Drum-Kits.sf3", "C:/app/soundfonts/Synth-Drum-Kits.sf3" },
                                             { "Mine.sf3", "C:/user/SoundFonts/Mine.sf3" } };
    EXPECT_EQ(chooseDefaultSoundFont(fonts, ""), "C:/user/SoundFonts/Mine.sf3");
    // ...unless the user picked them, or nothing else is installed
    EXPECT_EQ(chooseDefaultSoundFont(fonts, "synth-drum-kits.sf3"), "C:/app/soundfonts/Synth-Drum-Kits.sf3");
    EXPECT_EQ(chooseDefaultSoundFont({ fonts[0] }, ""), "C:/app/soundfonts/Synth-Drum-Kits.sf3");

    // daw/main (ADR-0026): the built-in Synth Orchestra plays melodic tracks when nothing else is installed, but a
    // user's own SoundFont (a full General MIDI set) comes first, even when it sorts after it
    const std::vector<SoundFontFile> builtIn { fonts[0], { "Synth-Orchestra.sf3", "C:/app/soundfonts/Synth-Orchestra.sf3" } };
    EXPECT_EQ(chooseDefaultSoundFont(builtIn, ""), "C:/app/soundfonts/Synth-Orchestra.sf3");
    auto withUser = builtIn;
    withUser.push_back({ "Zebra GM.sf2", "C:/user/SoundFonts/Zebra GM.sf2" });
    EXPECT_EQ(chooseDefaultSoundFont(withUser, ""), "C:/user/SoundFonts/Zebra GM.sf2");
}

TEST(MidiLibrary, ResolvesStoredSoundFonts)
{
    const std::string def = "C:/app/soundfonts/GeneralUser-GS.sf2";
    EXPECT_EQ(resolveSoundFont(LIBRARY, "", def), def);
    EXPECT_EQ(resolveSoundFont(LIBRARY, "fluidr3_gm.sf2", def), "C:/app/soundfonts/FluidR3_GM.sf2");
    EXPECT_EQ(resolveSoundFont(LIBRARY, "D:/elsewhere/x.sf2", def), "D:/elsewhere/x.sf2");
}

TEST(MidiLibrary, PatternNamesFromFileNames)
{
    EXPECT_EQ(patternDisplayName("02-funk-groove.mid"), "Funk groove");
    EXPECT_EQ(patternDisplayName("bass_line.midi"), "Bass line");
    EXPECT_EQ(patternDisplayName("Arp up.mid"), "Arp up");
}

// ---- pattern categories (genre / kind)

TEST(MidiLibrary, SplitsPatternFoldersIntoGenreAndKind)
{
    EXPECT_EQ(splitPatternFolder("House & EDM/Drums"), std::make_pair(std::string("House & EDM"), std::string("Drums")));
    EXPECT_EQ(splitPatternFolder("Jazz\\Bass"), std::make_pair(std::string("Jazz"), std::string("Bass")));
    EXPECT_EQ(splitPatternFolder("Drums"), std::make_pair(std::string("Drums"), std::string()));
    EXPECT_EQ(splitPatternFolder("."), std::make_pair(std::string(), std::string()));
    EXPECT_EQ(splitPatternFolder(""), std::make_pair(std::string(), std::string()));
    // Deeper folders keep the first two levels
    EXPECT_EQ(splitPatternFolder("Mine/Chords/Old"), std::make_pair(std::string("Mine"), std::string("Chords")));
}

TEST(MidiLibrary, DrumPatternsAreFoundByKindOrOldStyleCategory)
{
    EXPECT_TRUE(isDrumPattern({ "Rock", "Drums", "Beat", "" }));
    EXPECT_TRUE(isDrumPattern({ "Drums", "", "Beat", "" })); // a user's <Patterns>/Drums folder
    EXPECT_FALSE(isDrumPattern({ "Rock", "Bass", "Line", "" }));
    EXPECT_FALSE(isDrumPattern({ "Drum & Bass", "Chords", "Pads", "" }));
}

TEST(MidiLibrary, SortsPatternsByGenreThenKind)
{
    std::vector<MidiPattern> patterns {
        { "Rock", "Melodies", "Riff", "r/m/01.mid" },
        { "jazz", "Chords", "ii-V-I", "j/c/01.mid" },
        { "Rock", "Drums", "Beat 2", "r/d/02.mid" },
        { "Rock", "Bass", "Root", "r/b/01.mid" },
        { "Rock", "Drums", "Beat 1", "r/d/01.mid" },
        { "Rock", "Extras", "Odd", "r/x/01.mid" },
        { "Rock", "", "Loose", "r/01.mid" },
        { "Ambient & Cinematic", "Arpeggios", "Arp", "a/a/01.mid" },
    };
    sortPatterns(patterns);
    std::vector<std::string> names;
    for (const auto& p : patterns) {
        names.push_back(p.name);
    }
    EXPECT_EQ(names, (std::vector<std::string> { "Arp", "ii-V-I", "Loose", "Beat 1", "Beat 2", "Root", "Riff", "Odd" }));

    const auto groups = groupPatterns(patterns);
    ASSERT_EQ(groups.size(), 3u);
    EXPECT_EQ(groups[0].category, "Ambient & Cinematic");
    EXPECT_EQ(groups[1].category, "jazz");
    EXPECT_EQ(groups[2].category, "Rock");
    EXPECT_EQ(groups[2].patterns, (std::vector<size_t> { 2, 3, 4, 5, 6, 7 }));
}

TEST(MidiLibrary, KindOrder)
{
    EXPECT_LT(patternKindOrder("Drums"), patternKindOrder("bass"));
    EXPECT_LT(patternKindOrder("Bass"), patternKindOrder("Chords"));
    EXPECT_LT(patternKindOrder("Chords"), patternKindOrder("Melodies"));
    EXPECT_LT(patternKindOrder("Melodies"), patternKindOrder("Arpeggios"));
    EXPECT_LT(patternKindOrder("Arpeggios"), patternKindOrder("Something else"));
    EXPECT_LT(patternKindOrder(""), patternKindOrder("Drums"));
}

// ---- instrument families

TEST(MidiLibrary, ProgramsMapToGeneralMidiFamiliesInBlocksOfEight)
{
    EXPECT_EQ(instrumentFamily(0, 0), InstrumentFamily::Piano);
    EXPECT_EQ(instrumentFamily(0, 7), InstrumentFamily::Piano);
    EXPECT_EQ(instrumentFamily(0, 8), InstrumentFamily::ChromaticPercussion);
    EXPECT_EQ(instrumentFamily(0, 16), InstrumentFamily::Organ);
    EXPECT_EQ(instrumentFamily(0, 24), InstrumentFamily::Guitar);
    EXPECT_EQ(instrumentFamily(0, 33), InstrumentFamily::Bass);
    EXPECT_EQ(instrumentFamily(0, 40), InstrumentFamily::Strings);
    EXPECT_EQ(instrumentFamily(0, 52), InstrumentFamily::Ensemble);   // choir aahs
    EXPECT_EQ(instrumentFamily(0, 56), InstrumentFamily::Brass);
    EXPECT_EQ(instrumentFamily(0, 65), InstrumentFamily::Reed);       // alto sax
    EXPECT_EQ(instrumentFamily(0, 73), InstrumentFamily::Pipe);       // flute
    EXPECT_EQ(instrumentFamily(0, 80), InstrumentFamily::SynthLead);
    EXPECT_EQ(instrumentFamily(0, 88), InstrumentFamily::SynthPad);
    EXPECT_EQ(instrumentFamily(0, 96), InstrumentFamily::SynthEffects);
    EXPECT_EQ(instrumentFamily(0, 104), InstrumentFamily::Ethnic);
    EXPECT_EQ(instrumentFamily(0, 112), InstrumentFamily::Percussive);
    EXPECT_EQ(instrumentFamily(0, 127), InstrumentFamily::SoundEffects);
    // Variation banks keep the program's family; bank 128 is always a drum kit
    EXPECT_EQ(instrumentFamily(8, 4), InstrumentFamily::Piano);
    EXPECT_EQ(instrumentFamily(128, 0), InstrumentFamily::DrumKits);
    EXPECT_EQ(instrumentFamily(128, 40), InstrumentFamily::DrumKits);
    // Out-of-range programs are clamped
    EXPECT_EQ(instrumentFamily(0, -3), InstrumentFamily::Piano);
    EXPECT_EQ(instrumentFamily(0, 300), InstrumentFamily::SoundEffects);
    EXPECT_EQ(INSTRUMENT_FAMILY_COUNT, 17);
}

TEST(MidiLibrary, GroupsInstrumentsByFamily)
{
    const std::vector<SoundFontInstrument> instruments {
        { 128, 0, "Standard Kit" },
        { 0, 33, "Fingered Bass" },
        { 8, 0, "Piano Variation" },
        { 0, 1, "Bright Piano" },
        { 0, 0, "Grand Piano" },
        { 0, 32, "Acoustic Bass" },
    };
    const auto groups = groupInstruments(instruments);
    ASSERT_EQ(groups.size(), 3u);
    EXPECT_EQ(groups[0].family, InstrumentFamily::Piano);
    EXPECT_EQ(groups[0].instruments, (std::vector<size_t> { 4, 2, 3 })); // program, then bank
    EXPECT_EQ(groups[1].family, InstrumentFamily::Bass);
    EXPECT_EQ(groups[1].instruments, (std::vector<size_t> { 5, 1 }));
    EXPECT_EQ(groups[2].family, InstrumentFamily::DrumKits);
    EXPECT_EQ(groups[2].instruments, (std::vector<size_t> { 0 }));
    EXPECT_TRUE(groupInstruments({}).empty());
}

TEST(MidiLibrary, PatternPreviewSoundSuitsThePattern)
{
    const auto sound = [](const char* genre, const char* kind) {
        const PatternPreviewSound s = patternPreviewSound({ genre, kind, "x", "x.mid" });
        return std::make_pair(s.bank, s.program);
    };
    const auto family = [](const char* genre, const char* kind) {
        const PatternPreviewSound s = patternPreviewSound({ genre, kind, "x", "x.mid" });
        return instrumentFamily(s.bank, s.program);
    };
    // Drums on a drum kit, whatever the genre
    for (const char* genre : { "Pop", "Jazz", "Techno", "Metal", "Classical", "Some new genre" }) {
        EXPECT_EQ(family(genre, "Drums"), InstrumentFamily::DrumKits) << genre;
    }
    EXPECT_EQ(sound("Pop", "Drums"), std::make_pair(128, 0));
    EXPECT_EQ(sound("House & EDM", "Drums"), std::make_pair(128, 25)); // TR-808
    // Bass on a bass
    for (const char* genre : { "Pop", "Jazz", "Techno", "Metal", "Reggae", "Some new genre" }) {
        EXPECT_EQ(family(genre, "Bass"), InstrumentFamily::Bass) << genre;
    }
    // Piano is the plain default for chords and melodies
    EXPECT_EQ(sound("Pop", "Chords"), std::make_pair(0, 0));
    EXPECT_EQ(sound("Pop", "Melodies"), std::make_pair(0, 0));
    EXPECT_EQ(sound("Some new genre", "Arpeggios"), std::make_pair(0, 0));
    EXPECT_EQ(sound("Some new genre", ""), std::make_pair(0, 0));
    // Genre flavours (case doesn't matter)
    EXPECT_EQ(family("Rock", "Chords"), InstrumentFamily::Guitar);
    EXPECT_EQ(family("synthwave & 80s", "Chords"), InstrumentFamily::SynthPad);
    EXPECT_EQ(family("Video Game & Chiptune", "Melodies"), InstrumentFamily::SynthLead);
    EXPECT_EQ(family("Video Game & Chiptune", "Drums"), InstrumentFamily::DrumKits);
    EXPECT_EQ(family("Jazz", "Chords"), InstrumentFamily::Piano); // electric piano
    // A "Drums" genre folder (old user layout) is drums too
    EXPECT_EQ(family("Drums", ""), InstrumentFamily::DrumKits);
}

// daw/main: the play buttons in the instrument and sound menus
TEST(SoundPreview, ScaleThenChordAndABeatOnDrumKits)
{
    double loop = 0.0;
    const auto notes = soundPreviewNotes(false, loop);
    ASSERT_EQ(notes.size(), 12u);
    const int scale[] = { 60, 62, 64, 65, 67, 69, 71, 72 };
    for (size_t i = 0; i < 8; ++i) {
        EXPECT_EQ(notes[i].pitch, scale[i]);
        if (i > 0) {
            EXPECT_GE(notes[i].start, notes[i - 1].end); // one at a time
        }
    }
    for (size_t i = 8; i < notes.size(); ++i) {
        EXPECT_DOUBLE_EQ(notes[i].start, notes[8].start); // the chord, together
        EXPECT_GT(notes[i].start, notes[7].start);
    }
    for (const auto& n : notes) {
        EXPECT_LT(n.start, n.end);
        EXPECT_LE(n.end, loop); // everything ends before it starts again
    }

    double drumLoop = 0.0;
    const auto beat = soundPreviewNotes(true, drumLoop);
    auto has = [&](int pitch) { return std::any_of(beat.begin(), beat.end(), [&](const auto& n) { return n.pitch == pitch; }); };
    EXPECT_TRUE(has(36));
    EXPECT_TRUE(has(38));
    EXPECT_TRUE(has(42));
    for (const auto& n : beat) {
        EXPECT_LE(n.end, drumLoop);
    }
    EXPECT_NE(soundPreviewKey("a.sf2", 0, 1), soundPreviewKey("a.sf2", 0, 10));
}
