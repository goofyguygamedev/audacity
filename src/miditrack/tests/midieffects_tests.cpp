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

// ---- daw/main: the realtime path playback uses (RealtimeEffectManager via its scopes)

#include <algorithm>
#include <memory>
#include <vector>

#include "au3-project/Project.h"
#include "au3-realtime-effects/EffectCurveSchedule.h"
#include "au3-realtime-effects/RealtimeEffectManager.h"
#include "au3-track/Track.h"

namespace {
//! A realtime effect that halves everything
class HalvingInstance final : public EffectInstance
{
public:
    size_t GetBlockSize() const override { return 512; }
    size_t SetBlockSize(size_t n) override { return n; }
    unsigned GetAudioInCount() const override { return 2; }
    unsigned GetAudioOutCount() const override { return 2; }
    bool ProcessInitialize(EffectSettings&, double, ChannelNames) override { return true; }
    bool ProcessFinalize() noexcept override { return true; }
    size_t ProcessBlock(EffectSettings&, const float* const* in, float* const* out, size_t len) override
    {
        for (int c = 0; c < 2; ++c) {
            std::transform(in[c], in[c] + len, out[c], [](float x) { return 0.5f * x; });
        }
        return len;
    }
    bool RealtimeInitialize(EffectSettings&, double, size_t) override { return true; }
    bool RealtimeAddProcessor(EffectSettings&, EffectOutputs*, unsigned, float) override { return true; }
    bool RealtimeFinalize(EffectSettings&) noexcept override { return true; }
    size_t RealtimeProcess(size_t, EffectSettings& s, const float* const* in, float* const* out, size_t n) override
    {
        return ProcessBlock(s, in, out, n);
    }
};

class HalvingFactory final : public au::project::DummyEffectInstanceFactory
{
public:
    std::shared_ptr<EffectInstance> MakeInstance() const override { return std::make_shared<HalvingInstance>(); }
};

RealtimeEffectState::EffectFactory::Scope halvingEffects()
{
    static HalvingFactory factory;
    return RealtimeEffectState::EffectFactory::Scope {
        [](const PluginID&) -> const EffectInstanceFactory* { return &factory; }
    };
}

//! Runs one block of 1.0s through the track's stack the way AudioIO does; returns the left output
std::vector<float> processThroughStack(const std::shared_ptr<AudacityProject>& project, const NoteTrack& track,
                                       const double* times)
{
    constexpr size_t n = 256;
    constexpr double rate = 48000.0;
    std::vector<std::vector<float> > io(2, std::vector<float>(n, 1.0f));
    std::vector<std::vector<float> > scratch(3, std::vector<float>(n, 0.0f));
    float* buffers[2] = { io[0].data(), io[1].data() };
    float* scratchPtrs[3] = { scratch[0].data(), scratch[1].data(), scratch[2].data() };

    RealtimeEffects::InitializationScope init(project, rate, 2, n);
    init.AddGroup(track, 2, rate, n);
    {
        RealtimeEffects::ProcessingScope scope(init, project);
        scope.Process(&track, buffers, scratchPtrs, scratchPtrs[2], 2, n, times);
    }
    return io[0];
}
}

TEST(MidiTrackEffects, PlaybackRunsTheTrackStackOnItsSynth)
{
    const auto scope = halvingEffects();
    auto project = AudacityProject::Create();
    auto* track = TrackList::Get(*project).Add(std::make_shared<NoteTrack>());
    ASSERT_TRUE(RealtimeEffectList::Get(*track).AddState(RealtimeEffectState::make_shared(kEffectId)));

    const auto out = processThroughStack(project, *track, nullptr);
    EXPECT_NEAR(out.front(), 0.5f, 1e-6f);
    EXPECT_NEAR(out.back(), 0.5f, 1e-6f);
}

TEST(MidiTrackEffects, CurveDrivenEffectFollowsItsScheduleInPlayback)
{
    const auto scope = halvingEffects();
    auto project = AudacityProject::Create();
    auto* track = TrackList::Get(*project).Add(std::make_shared<NoteTrack>());
    const auto state = RealtimeEffectState::make_shared(kEffectId);
    ASSERT_TRUE(RealtimeEffectList::Get(*track).AddState(state));
    state->SetCurveId(7);
    auto schedule = std::make_shared<EffectCurveSchedule>();
    schedule->segments.push_back({ 0.0, 1.0, { 1.0f, 1.0f } }); // fully wet over the first second
    state->SetCurveSchedule(schedule);

    std::vector<double> times(256);
    for (size_t i = 0; i < times.size(); ++i) {
        times[i] = 0.25 + i / 48000.0;
    }
    const auto wet = processThroughStack(project, *track, times.data());
    EXPECT_NEAR(wet.front(), 0.5f, 1e-4f);

    std::fill(times.begin(), times.end(), 5.0); // outside the curve: dry
    const auto dry = processThroughStack(project, *track, times.data());
    EXPECT_NEAR(dry.front(), 1.0f, 1e-4f);
}

// ---- daw/main: the live keyboard stream runs its own copies of the track's effects

#include "au3-note-track/LiveEffectChain.h"

using notetracksynth::LiveEffectChain;

namespace {
//! A one-channel realtime effect that scales by 0.25 (so it needs one processor per channel)
class MonoQuarterInstance final : public EffectInstance
{
public:
    size_t GetBlockSize() const override { return 100; } // smaller than a callback: blocks are split
    size_t SetBlockSize(size_t) override { return 100; }
    unsigned GetAudioInCount() const override { return 1; }
    unsigned GetAudioOutCount() const override { return 1; }
    bool ProcessInitialize(EffectSettings&, double, ChannelNames) override { return true; }
    bool ProcessFinalize() noexcept override { return true; }
    size_t ProcessBlock(EffectSettings&, const float* const* in, float* const* out, size_t len) override
    {
        std::transform(in[0], in[0] + len, out[0], [](float x) { return 0.25f * x; });
        return len;
    }
    bool RealtimeInitialize(EffectSettings&, double, size_t) override { return true; }
    bool RealtimeAddProcessor(EffectSettings&, EffectOutputs*, unsigned, float) override { ++processors; return true; }
    bool RealtimeFinalize(EffectSettings&) noexcept override { return true; }
    size_t RealtimeProcess(size_t, EffectSettings& s, const float* const* in, float* const* out, size_t n) override
    {
        return ProcessBlock(s, in, out, n);
    }
    int processors = 0;
};

std::shared_ptr<MonoQuarterInstance> g_lastMono;

class MonoQuarterFactory final : public au::project::DummyEffectInstanceFactory
{
public:
    std::shared_ptr<EffectInstance> MakeInstance() const override
    {
        g_lastMono = std::make_shared<MonoQuarterInstance>();
        return g_lastMono;
    }
};

const PluginID kMonoId = wxT("au-test:mono-quarter");

RealtimeEffectState::EffectFactory::Scope mixedEffects()
{
    static HalvingFactory halving;
    static MonoQuarterFactory mono;
    return RealtimeEffectState::EffectFactory::Scope {
        [](const PluginID& id) -> const EffectInstanceFactory* {
            return id == kMonoId ? static_cast<const EffectInstanceFactory*>(&mono) : &halving;
        }
    };
}

std::vector<float> liveProcess(LiveEffectChain& chain, size_t frames)
{
    std::vector<float> io(frames * 2, 1.0f);
    chain.Process(io.data(), frames);
    return io;
}
}

TEST(MidiLiveEffects, KeyboardStreamRunsTheStackInOrder)
{
    const auto scope = mixedEffects();
    const auto halve = RealtimeEffectState::make_shared(kEffectId);
    const auto quarter = RealtimeEffectState::make_shared(kMonoId);
    const auto chain = LiveEffectChain::Build({ halve, quarter }, 48000.0, 256);
    ASSERT_TRUE(chain);
    EXPECT_EQ(g_lastMono->processors, 2); // a mono effect gets one processor per channel

    const auto out = liveProcess(*chain, 1000); // more than one buffer and many effect blocks
    for (size_t i = 0; i < out.size(); i += 37) {
        EXPECT_NEAR(out[i], 0.125f, 1e-6f) << i;
    }
    EXPECT_NEAR(out.back(), 0.125f, 1e-6f);
}

TEST(MidiLiveEffects, BypassFollowsTheOriginalAndCurveEffectsAreLeftOut)
{
    const auto scope = mixedEffects();
    const auto halve = RealtimeEffectState::make_shared(kEffectId);
    const auto curve = RealtimeEffectState::make_shared(kEffectId);
    curve->SetCurveId(3); // follows a clip curve: not live
    const auto chain = LiveEffectChain::Build({ halve, curve }, 48000.0);
    ASSERT_TRUE(chain);
    EXPECT_EQ(chain->Sources().size(), 2u);
    EXPECT_NEAR(liveProcess(*chain, 64)[0], 0.5f, 1e-6f);

    halve->SetActive(false);
    if (auto access = halve->GetAccess()) {
        access->Flush();
    }
    chain->SyncSettings();
    EXPECT_NEAR(liveProcess(*chain, 64)[0], 1.0f, 1e-6f);

    halve->SetActive(true);
    if (auto access = halve->GetAccess()) {
        access->Flush();
    }
    chain->SyncSettings();
    EXPECT_NEAR(liveProcess(*chain, 64)[0], 0.5f, 1e-6f);
}
