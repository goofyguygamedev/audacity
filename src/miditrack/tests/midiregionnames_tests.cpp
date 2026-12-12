/*
* Audacity: A Digital Audio Editor
*
* daw/main: each MIDI loop box keeps the name of the pattern or file it came from (shown in its
* right-click menu), saved in the "daw_region_names" attribute next to "daw_regions".
*/
#include <gtest/gtest.h>

#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/MidiLoopRegions.h"
#include "au3-xml/XMLFileReader.h"
#include "au3-xml/XMLWriter.h"

namespace {
//! A track with note data, as every track with loop boxes has (without it WriteXML writes a bare clone)
std::shared_ptr<NoteTrack> trackWithNotes()
{
    auto track = std::make_shared<NoteTrack>();
    track->GetSeq();
    return track;
}

MidiLoopRegions::Region box(double start, double end, const std::string& name)
{
    MidiLoopRegions::Region r;
    r.start = start;
    r.end = end;
    r.loopLength = end - start;
    r.name = name;
    return r;
}
}

TEST(MidiRegionNames, NamesAreSavedAndLoadedWithTheirBoxes)
{
    auto track = trackWithNotes();
    // Separators and the escape character itself must survive, and so must UTF-8 and an empty name
    MidiLoopRegions::Get(*track).regions = {
        box(0.0, 2.0, "Funk & Soul \xE2\x80\xBA Drums \xE2\x80\xBA 03; 100% tight"),
        box(2.0, 4.0, ""),
        box(4.0, 8.0, "Recording"),
    };

    XMLStringWriter xml;
    track->WriteXML(xml);
    EXPECT_NE(xml.find(wxT("daw_region_names")), wxString::npos);

    auto loaded = std::make_shared<NoteTrack>();
    // A project load builds every attachment first (NoteTrack factory: BuildAll); only built ones read attributes
    MidiLoopRegions::Get(*loaded);
    XMLFileReader reader;
    ASSERT_TRUE(reader.ParseString(loaded.get(), xml)) << reader.GetErrorStr().Translation().ToStdString();
    const auto& regions = MidiLoopRegions::Get(*loaded).regions;
    ASSERT_EQ(regions.size(), 3u);
    EXPECT_EQ(regions[0].name, "Funk & Soul \xE2\x80\xBA Drums \xE2\x80\xBA 03; 100% tight");
    EXPECT_EQ(regions[1].name, "");
    EXPECT_EQ(regions[2].name, "Recording");
    EXPECT_DOUBLE_EQ(regions[2].start, 4.0);
}

TEST(MidiRegionNames, BoxesWithoutNamesWriteNoNamesAttribute)
{
    auto track = trackWithNotes();
    MidiLoopRegions::Get(*track).regions = { box(0.0, 2.0, "") };
    XMLStringWriter xml;
    track->WriteXML(xml);
    EXPECT_NE(xml.find(wxT("daw_regions")), wxString::npos);
    EXPECT_EQ(xml.find(wxT("daw_region_names")), wxString::npos);
}

TEST(MidiRegionNames, CopyingATrackKeepsTheNames)
{
    auto track = std::make_shared<NoteTrack>();
    MidiLoopRegions::Get(*track).regions = { box(0.0, 2.0, "Pop \xE2\x80\xBA Bass \xE2\x80\xBA 01") };
    auto copy = std::make_shared<NoteTrack>();
    MidiLoopRegions::Get(*track).CopyTo(*copy);
    ASSERT_EQ(MidiLoopRegions::Get(*copy).regions.size(), 1u);
    EXPECT_EQ(MidiLoopRegions::Get(*copy).regions[0].name, "Pop \xE2\x80\xBA Bass \xE2\x80\xBA 01");
}
