/*
* Audacity: A Digital Audio Editor
*
* daw/main: effect curves (ADR-0015): the curve shape, the schedules the audio thread reads, the
* dry/wet blend used by playback and export, and saving curves with clips, boxes and effects.
*/
#include <gtest/gtest.h>

#include <cmath>

#include "au3-clip-processing/EffectCurveSpline.h"
#include "au3-effects/EffectCurveInstance.h"
#include "au3-note-track/MidiLoopRegions.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-realtime-effects/EffectCurveSchedule.h"
#include "au3-realtime-effects/RealtimeEffectList.h"
#include "au3-realtime-effects/RealtimeEffectState.h"
#include "au3-wave-track/WaveClipEffectCurves.h"
#include "au3-xml/XMLFileReader.h"
#include "au3-xml/XMLWriter.h"

#include "project/tests/mocks/dummyeffectinstancefactory.h"

#include "../internal/effectcurveschedules.h"

using namespace au::effectcurves;

namespace {
const PluginID kEffectId = wxT("au-test:effect-curve");

RealtimeEffectState::EffectFactory::Scope dummyEffects()
{
    return RealtimeEffectState::EffectFactory::Scope {
        [](const PluginID&) -> const EffectInstanceFactory* { return &au::project::dummyFactory(); }
    };
}

//! An effect that silences everything, so the output of a blend is dry * (1 - amount)
class SilencingInstance final : public EffectInstance
{
public:
    size_t GetBlockSize() const override { return 512; }
    size_t SetBlockSize(size_t n) override { return n; }
    unsigned GetAudioInCount() const override { return 1; }
    unsigned GetAudioOutCount() const override { return 1; }
    bool ProcessInitialize(EffectSettings&, double, ChannelNames) override { return true; }
    bool ProcessFinalize() noexcept override { return true; }
    size_t ProcessBlock(EffectSettings&, const float* const*, float* const* out, size_t len) override
    {
        std::fill_n(out[0], len, 0.0f);
        return len;
    }
};

EffectCurveSchedule rampSchedule(double start, double end)
{
    EffectCurveSchedule schedule;
    schedule.segments.push_back({ start, end, { 0.0f, 1.0f } });
    return schedule;
}
}

TEST(EffectCurveSpline, PassesThroughItsPointsAndStaysInRange)
{
    const std::vector<double> points { 0.0, 1.0, 0.25, 0.75 };
    for (int i = 0; i < 4; ++i) {
        EXPECT_NEAR(effectcurve::evaluate(points, effectcurve::pointX(i, 4)), points[i], 1e-9);
    }
    for (double t = 0.0; t <= 1.0; t += 0.01) {
        const double v = effectcurve::evaluate(points, t);
        EXPECT_GE(v, 0.0);
        EXPECT_LE(v, 1.0);
    }
    // Two points make a straight line
    EXPECT_NEAR(effectcurve::evaluate({ 0.2, 0.6 }, 0.5), 0.4, 1e-9);
}

TEST(EffectCurveSpline, ResamplingKeepsTheShapeAndTextRoundTrips)
{
    const auto points = effectcurve::defaultPoints();
    const auto more = effectcurve::resampled(points, 9);
    ASSERT_EQ(more.size(), 9u);
    EXPECT_NEAR(more[4], 1.0, 1e-9);
    EXPECT_NEAR(more.front(), 0.0, 1e-9);
    EXPECT_EQ(effectcurve::resampled(points, 1).size(), static_cast<size_t>(effectcurve::minPoints));
    EXPECT_EQ(effectcurve::resampled(points, 40).size(), static_cast<size_t>(effectcurve::maxPoints));

    EXPECT_EQ(effectcurve::fromString(effectcurve::toString({ 0.0, 0.5, 1.0 })), (std::vector<double> { 0.0, 0.5, 1.0 }));
    EXPECT_TRUE(effectcurve::fromString("0.5").empty()); // one point is not a curve
    EXPECT_EQ(effectcurve::fromString("2 -1"), (std::vector<double> { 1.0, 0.0 })); // clamped
}

TEST(EffectCurveSchedule, AmountIsInterpolatedAndZeroOutsideTheCurves)
{
    auto schedule = rampSchedule(1.0, 3.0);
    EXPECT_FLOAT_EQ(schedule.GainAt(0.5), 0.0f);
    EXPECT_FLOAT_EQ(schedule.GainAt(1.0), 0.0f);
    EXPECT_FLOAT_EQ(schedule.GainAt(2.0), 0.5f);
    EXPECT_FLOAT_EQ(schedule.GainAt(3.0), 1.0f);
    EXPECT_FLOAT_EQ(schedule.GainAt(3.5), 0.0f);
    // Overlapping curves of one effect: the larger amount wins
    schedule.segments.push_back({ 1.5, 2.5, { 0.9f, 0.9f } });
    EXPECT_FLOAT_EQ(schedule.GainAt(2.0), 0.9f);
}

TEST(EffectCurveSchedule, BlendMixesWetBackTowardsDry)
{
    const auto schedule = rampSchedule(0.0, 1.0);
    float dryData[3] = { 1.0f, 1.0f, 1.0f };
    float wetData[3] = { 0.0f, 0.0f, 0.0f };
    const float* dry[1] = { dryData };
    float* wet[1] = { wetData };
    const double times[3] = { 0.0, 0.5, 1.0 };
    schedule.Blend(dry, wet, 1, times, 3);
    EXPECT_FLOAT_EQ(wetData[0], 1.0f); // amount 0: dry
    EXPECT_FLOAT_EQ(wetData[1], 0.5f);
    EXPECT_FLOAT_EQ(wetData[2], 0.0f); // amount 1: wet
}

TEST(EffectCurveInstance, ExportFollowsTheCurveFromTheMixStart)
{
    // The curve rises from 0 at 2 s to 1 at 3 s; the export starts at 1.5 s, at 10 samples a second
    auto schedule = std::make_shared<EffectCurveSchedule>(rampSchedule(2.0, 3.0));
    EffectCurveInstance instance(std::make_shared<SilencingInstance>(), schedule, 1.5);
    EffectSettings settings;
    ASSERT_TRUE(instance.ProcessInitialize(settings, 10.0, nullptr));

    std::vector<float> in(20, 1.0f), out(20, -1.0f);
    const float* inBuf[1] = { in.data() };
    float* outBuf[1] = { out.data() };
    // Two blocks, so the position carries over
    ASSERT_EQ(instance.ProcessBlock(settings, inBuf, outBuf, 10), 10u);
    const float* inBuf2[1] = { in.data() + 10 };
    float* outBuf2[1] = { out.data() + 10 };
    ASSERT_EQ(instance.ProcessBlock(settings, inBuf2, outBuf2, 10), 10u);

    EXPECT_FLOAT_EQ(out[0], 1.0f);   // 1.5 s: before the curve, dry
    EXPECT_FLOAT_EQ(out[5], 1.0f);   // 2.0 s: amount 0
    EXPECT_NEAR(out[10], 0.5f, 1e-5f); // 2.5 s: half
    EXPECT_NEAR(out[15], 0.0f, 1e-5f); // 3.0 s: fully silenced
    EXPECT_FLOAT_EQ(out[19], 1.0f);  // 3.4 s: after the curve, dry
}

TEST(WaveClipEffectCurves, TextRoundTripsAndSkipsJunk)
{
    const std::vector<ClipEffectCurve> curves {
        { 42, 0.25, 4.5, { 0.0, 1.0, 0.0 } },
        { 9007199254740991ull, -1.0, 2.0, { 0.5, 0.25 } },
    };
    EXPECT_EQ(WaveClipEffectCurves::FromString(WaveClipEffectCurves::ToString(curves)), curves);
    EXPECT_TRUE(WaveClipEffectCurves::FromString("junk;0/0/1/0 1;5/2/1/0 1;7/0/1/0.5").empty());
}

TEST(MidiRegionEffectCurves, CurvesAreSavedAndLoadedWithTheirBoxes)
{
    auto track = std::make_shared<NoteTrack>();
    track->GetSeq();
    MidiLoopRegions::Region a;
    a.start = 0.0;
    a.end = 2.0;
    a.loopLength = 2.0;
    a.effectCurves = { { 11, { 0.0, 1.0 } }, { 12, { 0.25, 0.5, 0.75 } } };
    MidiLoopRegions::Region b;
    b.start = 2.0;
    b.end = 4.0;
    b.loopLength = 2.0;
    MidiLoopRegions::Get(*track).regions = { a, b };

    XMLStringWriter xml;
    track->WriteXML(xml);

    auto loaded = std::make_shared<NoteTrack>();
    MidiLoopRegions::Get(*loaded);
    XMLFileReader reader;
    ASSERT_TRUE(reader.ParseString(loaded.get(), xml)) << reader.GetErrorStr().Translation().ToStdString();
    const auto& regions = MidiLoopRegions::Get(*loaded).regions;
    ASSERT_EQ(regions.size(), 2u);
    EXPECT_EQ(regions[0].effectCurves, a.effectCurves);
    EXPECT_TRUE(regions[1].effectCurves.empty());
}

TEST(EffectCurveState, CurveIdIsSavedAndCopied)
{
    const auto scope = dummyEffects();
    auto track = std::make_shared<NoteTrack>();
    track->GetSeq();
    auto state = RealtimeEffectState::make_shared(kEffectId);
    state->SetCurveId(9007199254740990ull);
    ASSERT_TRUE(RealtimeEffectList::Get(*track).AddState(state));
    ASSERT_TRUE(RealtimeEffectList::Get(*track).AddState(RealtimeEffectState::make_shared(kEffectId)));

    EXPECT_EQ(state->Clone()->GetCurveId(), 9007199254740990ull);

    XMLStringWriter xml;
    track->WriteXML(xml);
    auto loaded = std::make_shared<NoteTrack>();
    XMLFileReader reader;
    ASSERT_TRUE(reader.ParseString(loaded.get(), xml)) << reader.GetErrorStr().Translation().ToStdString();
    const auto& list = RealtimeEffectList::Get(*loaded);
    ASSERT_EQ(list.GetStatesCount(), 2u);
    EXPECT_EQ(list.GetStateAt(0)->GetCurveId(), 9007199254740990ull);
    EXPECT_EQ(list.GetStateAt(1)->GetCurveId(), 0u);
}

TEST(EffectCurveSchedules, BoxCurvesDriveTheirEffectAndOthersStayDry)
{
    const auto scope = dummyEffects();
    auto track = std::make_shared<NoteTrack>();
    MidiLoopRegions::Region box;
    box.start = 4.0;
    box.end = 8.0;
    box.loopLength = 4.0;
    box.effectCurves = { { 5, { 0.0, 1.0 } } };
    MidiLoopRegions::Get(*track).regions = { box };

    auto driven = RealtimeEffectState::make_shared(kEffectId);
    driven->SetCurveId(5);
    auto orphan = RealtimeEffectState::make_shared(kEffectId);
    orphan->SetCurveId(6); // its curve was deleted
    auto plain = RealtimeEffectState::make_shared(kEffectId);
    auto& list = RealtimeEffectList::Get(*track);
    ASSERT_TRUE(list.AddState(driven));
    ASSERT_TRUE(list.AddState(orphan));
    ASSERT_TRUE(list.AddState(plain));

    applySchedules(*track);

    const auto schedule = driven->GetCurveSchedule();
    ASSERT_TRUE(schedule);
    ASSERT_EQ(schedule->segments.size(), 1u);
    EXPECT_DOUBLE_EQ(schedule->segments[0].start, 4.0);
    EXPECT_DOUBLE_EQ(schedule->segments[0].end, 8.0);
    EXPECT_NEAR(schedule->GainAt(6.0), 0.5f, 1e-3f);
    EXPECT_FLOAT_EQ(schedule->GainAt(3.0), 0.0f);

    ASSERT_TRUE(orphan->GetCurveSchedule());
    EXPECT_TRUE(orphan->GetCurveSchedule()->segments.empty());
    EXPECT_FALSE(plain->GetCurveSchedule());
}

TEST(EffectCurveSchedules, TableSizeGrowsWithLengthWithinLimits)
{
    EXPECT_EQ(tableSizeFor(0.0), 64u);
    EXPECT_EQ(tableSizeFor(10.0), 2000u);
    EXPECT_EQ(tableSizeFor(1e6), 16384u);
}
