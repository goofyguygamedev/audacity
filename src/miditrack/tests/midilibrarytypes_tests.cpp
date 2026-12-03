/*
* Audacity: A Digital Audio Editor
*
* daw/main: tests for the SoundFont and pattern library helpers.
*/
#include <gtest/gtest.h>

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
