/*
* Audacity: A Digital Audio Editor
*
* daw/main: a MIDI track remembers that the user picked its sound, so adding a pattern keeps it.
*/
#include <gtest/gtest.h>

#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/MidiTrackSound.h"
#include "au3-xml/XMLFileReader.h"
#include "au3-xml/XMLWriter.h"

#include "miditrack/miditracktypes.h"

using namespace au::miditrack;

TEST(MidiTrackSoundChoice, ChosenIsSavedAndLoaded)
{
    auto track = std::make_shared<NoteTrack>();
    track->GetSeq();
    // Even the default instrument, once picked, must survive (it is no longer "untouched")
    MidiTrackSound::Get(*track).chosen = true;
    EXPECT_FALSE(MidiTrackSound::Get(*track).isDefault());

    XMLStringWriter xml;
    track->WriteXML(xml);
    EXPECT_NE(xml.find(wxT("daw_sound_chosen")), wxString::npos);

    auto loaded = std::make_shared<NoteTrack>();
    MidiTrackSound::Get(*loaded); // a project load builds every attachment first
    XMLFileReader reader;
    ASSERT_TRUE(reader.ParseString(loaded.get(), xml));
    EXPECT_TRUE(MidiTrackSound::Get(*loaded).chosen);

    auto copy = std::make_shared<NoteTrack>();
    MidiTrackSound::Get(*loaded).CopyTo(*copy);
    EXPECT_TRUE(MidiTrackSound::Get(*copy).chosen);
}

TEST(MidiTrackSoundChoice, UntouchedTracksWriteNothing)
{
    auto track = std::make_shared<NoteTrack>();
    track->GetSeq();
    XMLStringWriter xml;
    track->WriteXML(xml);
    EXPECT_EQ(xml.find(wxT("daw_sound_chosen")), wxString::npos);
    EXPECT_EQ(xml.find(wxT("daw_soundfont")), wxString::npos);
}

TEST(MidiTrackSoundChoice, OnlyAnUntouchedDefaultSoundMayBeSwitchedByAPattern)
{
    EXPECT_TRUE(MidiTrackSoundInfo {}.isUntouchedDefault());
    EXPECT_FALSE((MidiTrackSoundInfo { "", 0, 0, true }).isUntouchedDefault());     // picked piano
    EXPECT_FALSE((MidiTrackSoundInfo { "", 0, 33, false }).isUntouchedDefault());   // older project: bass
    EXPECT_FALSE((MidiTrackSoundInfo { "My.sf2", 0, 0, false }).isUntouchedDefault());
    // The chosen mark doesn't make two equal sounds different
    EXPECT_TRUE((MidiTrackSoundInfo { "", 0, 5, true }) == (MidiTrackSoundInfo { "", 0, 5, false }));
}

TEST(MidiTrackSoundChoice, APatternGivesItsSoundOnlyWhenNoneWasPicked)
{
    // Untouched default track, empty or not: takes the pattern's sound
    EXPECT_TRUE(takesPatternSound(MidiTrackSoundInfo {}, false, false));
    EXPECT_TRUE(takesPatternSound(MidiTrackSoundInfo {}, false, true));
    // A sound an earlier pattern gave: kept while that pattern's notes are there, retaken when empty
    EXPECT_FALSE(takesPatternSound(MidiTrackSoundInfo { "", 0, 33, false }, false, true));
    EXPECT_TRUE(takesPatternSound(MidiTrackSoundInfo { "", 0, 33, false }, false, false));
    // Picked by the user: never replaced
    EXPECT_FALSE(takesPatternSound(MidiTrackSoundInfo { "", 0, 0, true }, false, false));
    EXPECT_FALSE(takesPatternSound(MidiTrackSoundInfo { "My.sf2", 0, 0, false }, false, false));
    EXPECT_FALSE(takesPatternSound(MidiTrackSoundInfo {}, true, false));   // sampled instrument
}
