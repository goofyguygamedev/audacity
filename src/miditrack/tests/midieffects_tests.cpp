/*
* Audacity: A Digital Audio Editor
*
* daw/main: MIDI tracks have a realtime effect stack like audio tracks. Playback already runs a
* track's stack on its synth (NoteTrackSynthSequence's channel group is the NoteTrack); these tests
* check the stack is saved and loaded with the track, which upstream only did for wave tracks.
*/
#include <gtest/gtest.h>

#include <filesystem>

#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/NoteTrackSynth.h"
#include "au3-realtime-effects/RealtimeEffectList.h"
#include "au3-realtime-effects/RealtimeEffectState.h"
#include "au3-xml/XMLFileReader.h"
#include "au3-xml/XMLWriter.h"

// A stand-in effect, so RealtimeEffectList::AddState succeeds without loading real plugins
#include "project/tests/mocks/dummyeffectinstancefactory.h"

namespace {
const PluginID kEffectId = wxT("au-test:midi-track-effect");

RealtimeEffectState::EffectFactory::Scope dummyEffects()
{
    return RealtimeEffectState::EffectFactory::Scope {
        [](const PluginID&) -> const EffectInstanceFactory* { return &au::project::dummyFactory(); }
    };
}
}

TEST(MidiTrackEffects, EffectStackIsSavedAndLoadedWithTheTrack)
{
    const auto scope = dummyEffects();

    auto track = std::make_shared<NoteTrack>();
    ASSERT_TRUE(RealtimeEffectList::Get(*track).AddState(RealtimeEffectState::make_shared(kEffectId)));
    ASSERT_TRUE(RealtimeEffectList::Get(*track).AddState(RealtimeEffectState::make_shared(kEffectId)));

    XMLStringWriter xml;
    track->WriteXML(xml);
    EXPECT_NE(xml.find(RealtimeEffectList::XMLTag()), wxString::npos);
    EXPECT_NE(xml.find(kEffectId), wxString::npos);

    auto loaded = std::make_shared<NoteTrack>();
    XMLFileReader reader;
    ASSERT_TRUE(reader.ParseString(loaded.get(), xml)) << reader.GetErrorStr().Translation().ToStdString();
    const auto& list = RealtimeEffectList::Get(*loaded);
    ASSERT_EQ(list.GetStatesCount(), 2u);
    EXPECT_EQ(list.GetStateAt(0)->GetID(), kEffectId);
}

TEST(MidiTrackEffects, TrackWithoutEffectsWritesNoEffectsElement)
{
    auto track = std::make_shared<NoteTrack>();
    XMLStringWriter xml;
    track->WriteXML(xml);
    EXPECT_EQ(xml.find(wxString::FromUTF8(RealtimeEffectList::XMLTag())), wxString::npos);
}

TEST(MidiTrackEffects, SynthPlaysThroughTheTracksEffectStack)
{
    const std::filesystem::path sf = std::filesystem::path(DAW_TEST_SOUNDFONT_DIR) / "GeneralUser-GS.sf2";
    if (!std::filesystem::exists(sf)) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    auto track = std::make_shared<NoteTrack>();
    auto sequence = NoteTrackSynthSequence::Create(*track, sf.string(), 44100.0);
    ASSERT_TRUE(sequence);
    // AudioIO and the export mixer look up a sequence's realtime effects by its channel group
    EXPECT_EQ(sequence->FindChannelGroup(), track.get());
}
