/*
* Audacity: A Digital Audio Editor
*
* daw/main: MIDI tracks in the export mix. Builds the mixer exactly as every export format does
* (ExportPluginHelpers::CreateMixer) for a project with a MIDI track, and checks it renders sound
* and follows mute/solo. The synth parts skip when the SoundFonts aren't downloaded.
*/
#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>

#include "au3-import-export/ExportPluginHelpers.h"
#include "au3-import-export/ExportUtils.h"
#include "au3-mixer/Mix.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/NoteTrackSynth.h"
#include "au3-project/Project.h"
#include "au3-track/Track.h"
#include "au3-wave-track/WaveTrack.h"
#include "allegro.h"

namespace {
std::string soundFont()
{
    const std::filesystem::path p = std::filesystem::path(DAW_TEST_SOUNDFONT_DIR) / "GeneralUser-GS.sf2";
    return std::filesystem::exists(p) ? p.string() : std::string();
}

NoteTrack* addMidiTrack(AudacityProject& project)
{
    auto& tracks = TrackList::Get(project);
    auto* track = tracks.Add(std::make_shared<NoteTrack>());
    Alg_seq& seq = track->GetSeq();
    seq.convert_to_seconds();
    int id = 0;
    for (float pitch : { 60.f, 64.f, 67.f }) {
        seq.add_event(seq.create_note(0.05, 0, id++, pitch, 110.f, 0.6), 0);
    }
    seq.set_dur(0.7);
    return track;
}

class MidiExportTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const std::string path = soundFont();
        ExportPluginHelpers::SetOtherTrackSequenceFactory([path](const PlayableTrack& t, double rate)
                                                          -> std::shared_ptr<const WideSampleSequence> {
            const auto* nt = dynamic_cast<const NoteTrack*>(&t);
            return nt ? NoteTrackSynthSequence::Create(*nt, path, rate, true) : nullptr;
        });
    }

    void TearDown() override
    {
        ExportPluginHelpers::SetOtherTrackSequenceFactory({});
    }

    //! Peak of the first second of the export mix
    static float renderPeak(const AudacityProject& project)
    {
        auto mixer = ExportPluginHelpers::CreateMixer(project, false, 0.0, 1.0, 2, 4096, true, 44100.0, floatSample, nullptr);
        float peak = 0.0f;
        for (size_t got = mixer->Process(); got > 0; got = mixer->Process()) {
            const float* buffer = reinterpret_cast<const float*>(mixer->GetBuffer());
            for (size_t i = 0; i < got * 2; ++i) {
                peak = std::max(peak, std::abs(buffer[i]));
            }
        }
        return peak;
    }
};
}

TEST_F(MidiExportTests, MidiTracksAreExportCandidates)
{
    auto project = AudacityProject::Create();
    NoteTrack* midi = addMidiTrack(*project);
    EXPECT_EQ(ExportUtils::FindExportOtherPlayableTracks(TrackList::Get(*project), false).size(), 1u);
    midi->SetMute(true);
    EXPECT_EQ(ExportUtils::FindExportOtherPlayableTracks(TrackList::Get(*project), false).size(), 0u);
}

TEST_F(MidiExportTests, SoloedMidiTrackSilencesAudioTracks)
{
    auto project = AudacityProject::Create();
    auto& tracks = TrackList::Get(*project);
    tracks.Add(WaveTrackFactory::Get(*project).Create(1));
    NoteTrack* midi = addMidiTrack(*project);
    EXPECT_EQ(ExportUtils::FindExportWaveTracks(tracks, false).size(), 1u);
    midi->SetSolo(true);
    EXPECT_EQ(ExportUtils::FindExportWaveTracks(tracks, false).size(), 0u);
    EXPECT_EQ(ExportUtils::FindExportOtherPlayableTracks(tracks, false).size(), 1u);
}

TEST_F(MidiExportTests, ExportMixRendersMidiTrack)
{
    if (soundFont().empty()) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    auto project = AudacityProject::Create();
    NoteTrack* midi = addMidiTrack(*project);
    EXPECT_GT(renderPeak(*project), 0.02f);

    midi->SetMute(true);
    // A muted MIDI track isn't an input at all: the mix is silent
    auto mixer = ExportPluginHelpers::CreateMixer(*project, false, 0.0, 1.0, 2, 4096, true, 44100.0, floatSample, nullptr);
    float peak = 0.0f;
    for (size_t got = mixer->Process(); got > 0; got = mixer->Process()) {
        const float* buffer = reinterpret_cast<const float*>(mixer->GetBuffer());
        for (size_t i = 0; i < got * 2; ++i) {
            peak = std::max(peak, std::abs(buffer[i]));
        }
    }
    EXPECT_LT(peak, 1e-6f);
}

TEST_F(MidiExportTests, MissingSoundFontExportsSilenceNotNothing)
{
    ExportPluginHelpers::SetOtherTrackSequenceFactory([](const PlayableTrack& t, double rate)
                                                      -> std::shared_ptr<const WideSampleSequence> {
        const auto* nt = dynamic_cast<const NoteTrack*>(&t);
        return nt ? NoteTrackSynthSequence::Create(*nt, "C:/does/not/exist.sf2", rate, true) : nullptr;
    });
    auto project = AudacityProject::Create();
    addMidiTrack(*project);
    EXPECT_LT(renderPeak(*project), 1e-6f); // renders (no crash, channels present), but silent
}
