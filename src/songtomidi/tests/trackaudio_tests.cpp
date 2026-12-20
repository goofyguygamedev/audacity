/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI from a track in a project, without the app around it
*/
#include <algorithm>
#include <cmath>

#include <gtest/gtest.h>

#include "au3-clip-processing/PlayableSequenceFactory.h"
#include "au3-project/Project.h"
#include "au3-project-rate/ProjectRate.h"
#include "au3-track/Track.h"
#include "au3-wave-track/WaveClip.h"
#include "au3-wave-track/WaveTrack.h"

#include "MockSampleBlockFactory.h"

#include "songtomidi/internal/trackaudio.h"
#include "songtomidi/internal/transcriber.h"

using namespace au::songtomidi;

namespace {
constexpr double RATE = 44100.0;

//! A stereo track with one clip from 1 s to 3 s: A4 on the left only, E5 from 2 s on the right only
std::shared_ptr<WaveTrack> makeTrack(AudacityProject& project)
{
    std::vector<float> left(static_cast<size_t>(2 * RATE));
    std::vector<float> right(left.size());
    for (size_t i = 0; i < left.size(); ++i) {
        const double t = static_cast<double>(i) / RATE;
        const auto tone = [](double f, double at) {
            double v = 0.0;
            for (int h = 1; h <= 5; ++h) {
                v += std::sin(2.0 * 3.14159265358979 * f * h * at) / (h * h);
            }
            return static_cast<float>(0.25 * std::min(1.0, at / 0.004) * std::exp(-1.5 * at) * v);
        };
        left[i] = t < 0.95 ? tone(440.0, t) : 0.0f;
        right[i] = t >= 1.0 && t < 1.95 ? tone(659.255, t - 1.0) : 0.0f;
    }
    // Samples in memory: the project has no file to keep them in
    WaveTrackFactory factory(ProjectRate::Get(project), std::make_shared<MockSampleBlockFactory>());
    auto track = factory.Create(2, floatSample, RATE);
    const auto clip = track->CreateClip(1.0, wxT("notes"));
    constSamplePtr buffers[] = { reinterpret_cast<constSamplePtr>(left.data()), reinterpret_cast<constSamplePtr>(right.data()) };
    clip->Append(buffers, floatSample, left.size(), 1, floatSample);
    clip->Flush();
    track->InsertInterval(clip, true);
    TrackList::Get(project).Add(track);
    return track;
}
}

TEST(TrackAudio, ReadsTheRangeWithBothChannelsAndConvertsIt)
{
    auto project = AudacityProject::Create();
    const auto track = makeTrack(*project);
    track->SetVolume(0.1f); // the mix doesn't matter
    track->SetMute(true);
    const auto sequence = PlayableSequenceFactory::Create(*track, track->GetClipInterfaces());
    const std::atomic<bool> stop { false };

    const std::vector<float> audio = readTrackAudio(sequence, 0.5, 3.5, RATE, stop);
    EXPECT_NEAR(static_cast<double>(audio.size()), 3.0 * RATE, 64.0);
    const auto peak = [&audio](double from, double to) {
        float most = 0.0f;
        for (size_t i = static_cast<size_t>(from * RATE); i < std::min(audio.size(), static_cast<size_t>(to * RATE)); ++i) {
            most = std::max(most, std::abs(audio[i]));
        }
        return most;
    };
    EXPECT_LT(peak(0.0, 0.49), 0.001f); // before the clip
    EXPECT_GT(peak(0.5, 0.7), 0.2f);    // left
    EXPECT_GT(peak(1.5, 1.7), 0.2f);    // right
    EXPECT_LT(peak(2.6, 3.0), 0.001f);

    PitchModel model;
    ASSERT_TRUE(model.load(std::string(DAW_TEST_TRANSCRIPTION_DIR) + "/basic-pitch.weights"));
    TranscribeSettings settings;
    settings.timing = Timing::AsPlayed;
    const Transcription heard = transcribe(audio, RATE, settings, model);
    ASSERT_EQ(heard.notes.size(), 2u);
    EXPECT_EQ(heard.notes[0].pitch, 69);
    EXPECT_NEAR(heard.notes[0].start, 0.5, 0.05);
    EXPECT_EQ(heard.notes[1].pitch, 76);
    EXPECT_NEAR(heard.notes[1].start, 1.5, 0.05);
}

TEST(TrackAudio, StopsWhenAsked)
{
    auto project = AudacityProject::Create();
    const auto track = makeTrack(*project);
    const std::atomic<bool> stop { true };
    EXPECT_TRUE(readTrackAudio(PlayableSequenceFactory::Create(*track, track->GetClipInterfaces()), 0.0, 3.0, RATE, stop).empty());
}
