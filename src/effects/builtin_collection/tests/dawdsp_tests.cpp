/*
 * Audacity: A Digital Audio Editor
 */
// daw/main: DSP checks for Feedback Delay, Bitcrusher and Fuzz.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include "delay/delayeffect.h"
#include "bitcrusher/bitcrushereffect.h"
#include "fuzz/fuzzeffect.h"
#include "envelopefilter/envelopefiltereffect.h"
#include "gate/gateeffect.h"
#include "orbit/orbiteffect.h"
#include "modulation/modulationdsp.h"

using namespace au::effects;

namespace {
constexpr double kRate = 48000.0;

template<typename State, typename Settings, typename Dsp>
std::vector<float> run(const Settings& settings, const std::vector<float>& input, size_t block = 512)
{
    State state;
    Dsp::init(state, settings, kRate);
    std::vector<float> out(input.size());
    for (size_t pos = 0; pos < input.size(); pos += block) {
        const size_t n = std::min(block, input.size() - pos);
        Dsp::process(state, settings, input.data() + pos, out.data() + pos, n);
    }
    return out;
}

std::vector<float> sine(double freq, double amp, size_t n)
{
    std::vector<float> v(n);
    for (size_t i = 0; i < n; ++i) {
        v[i] = static_cast<float>(amp * std::sin(2.0 * 3.14159265358979323846 * freq * i / kRate));
    }
    return v;
}

bool allFinite(const std::vector<float>& v)
{
    return std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x); });
}
}

TEST(DawDelayDsp, ImpulseEchoesAtTheDelayTime)
{
    DelaySettings s;
    s.mTime = 100.0;        // 4800 samples
    s.mFeedback = 50.0;
    s.mTone = 20000.0;      // (almost) no high cut
    s.mMix = 100.0;         // wet only

    std::vector<float> in(20000, 0.0f);
    in[0] = 1.0f;
    const auto out = run<DelayChannelState, DelaySettings, DelayDsp>(s, in);

    // Wet only: nothing before the first echo.
    for (size_t i = 0; i < 4790; ++i) {
        ASSERT_NEAR(out[i], 0.0f, 1e-6f) << i;
    }
    auto peakNear = [&](size_t centre) {
        float peak = 0.0f;
        for (size_t i = centre - 10; i < centre + 10; ++i) {
            peak = std::max(peak, std::fabs(out[i]));
        }
        return peak;
    };
    const float first = peakNear(4800);
    const float second = peakNear(9600);
    EXPECT_GT(first, 0.5f);
    // Each repeat is the feedback amount quieter.
    EXPECT_NEAR(second / first, 0.5f, 0.08f);
    EXPECT_TRUE(allFinite(out));
}

TEST(DawDelayDsp, DryOnlyAtZeroMix)
{
    DelaySettings s;
    s.mMix = 0.0;
    const auto in = sine(440.0, 0.5, 4096);
    const auto out = run<DelayChannelState, DelaySettings, DelayDsp>(s, in);
    for (size_t i = 0; i < in.size(); ++i) {
        ASSERT_FLOAT_EQ(out[i], in[i]);
    }
}

TEST(DawDelayDsp, MaxFeedbackStaysBounded)
{
    DelaySettings s;
    s.mTime = 10.0;
    s.mFeedback = 95.0;
    s.mMix = 50.0;
    const auto in = sine(220.0, 0.9, 48000 * 3);
    const auto out = run<DelayChannelState, DelaySettings, DelayDsp>(s, in);
    EXPECT_TRUE(allFinite(out));
    const float peak = *std::max_element(out.begin(), out.end(), [](float a, float b) { return std::fabs(a) < std::fabs(b); });
    EXPECT_LT(std::fabs(peak), 20.0f);
}

TEST(DawBitcrusherDsp, QuantizesToTheBitDepth)
{
    BitcrusherSettings s;
    s.mBits = 3.0;          // 4 steps per polarity
    s.mRate = kRate;        // no rate reduction
    s.mMix = 100.0;
    s.mOutput = 0.0;
    const auto out = run<BitcrusherChannelState, BitcrusherSettings, BitcrusherDsp>(s, sine(100.0, 0.95, 4800));

    std::set<int> levels;
    for (float v : out) {
        const float scaled = v * 4.0f;
        ASSERT_NEAR(scaled, std::round(scaled), 1e-4f);
        levels.insert(int(std::lround(scaled)));
    }
    EXPECT_LE(levels.size(), 9u);   // -4..4
    EXPECT_GE(levels.size(), 7u);
}

TEST(DawBitcrusherDsp, HoldsSamplesAtTheReducedRate)
{
    BitcrusherSettings s;
    s.mBits = 16.0;
    s.mRate = kRate / 8.0;  // each value held for 8 samples
    s.mMix = 100.0;
    const auto out = run<BitcrusherChannelState, BitcrusherSettings, BitcrusherDsp>(s, sine(50.0, 0.8, 8000));

    size_t changes = 0;
    for (size_t i = 1; i < out.size(); ++i) {
        if (out[i] != out[i - 1]) {
            ++changes;
        }
    }
    EXPECT_NEAR(double(changes), out.size() / 8.0, 3.0);
}

TEST(DawFuzzDsp, ClipsHardAndStaysBounded)
{
    FuzzSettings s;
    s.mFuzz = 100.0;
    s.mTone = 100.0;
    s.mLevel = 0.0;
    s.mMix = 100.0;
    const auto out = run<FuzzChannelState, FuzzSettings, FuzzDsp>(s, sine(220.0, 0.2, 48000));
    EXPECT_TRUE(allFinite(out));

    // After settling, a quiet sine comes out loud and squared: most samples are near the peak.
    float peak = 0.0f;
    for (size_t i = 4800; i < out.size(); ++i) {
        peak = std::max(peak, std::fabs(out[i]));
    }
    EXPECT_GT(peak, 0.6f);
    EXPECT_LE(peak, 1.2f);
    size_t nearPeak = 0;
    for (size_t i = 4800; i < out.size(); ++i) {
        if (std::fabs(out[i]) > 0.5f * peak) {
            ++nearPeak;
        }
    }
    EXPECT_GT(double(nearPeak) / (out.size() - 4800), 0.7);
}

TEST(DawFuzzDsp, DryOnlyAtZeroMix)
{
    FuzzSettings s;
    s.mMix = 0.0;
    const auto in = sine(440.0, 0.5, 4096);
    const auto out = run<FuzzChannelState, FuzzSettings, FuzzDsp>(s, in);
    for (size_t i = 0; i < in.size(); ++i) {
        ASSERT_FLOAT_EQ(out[i], in[i]);
    }
}

namespace {
double rms(const std::vector<float>& v, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to; ++i) {
        sum += double(v[i]) * v[i];
    }
    return std::sqrt(sum / double(to - from));
}
}

TEST(DawEnvelopeFilterDsp, LouderInputOpensTheFilter)
{
    EnvelopeFilterSettings s;
    s.mMode = EnvelopeFilterSettings::LowPass;
    s.mBaseFreq = 200.0;
    s.mRange = 5.0;          // up to 6.4 kHz
    s.mResonance = 0.7;
    s.mSensitivity = 60.0;
    s.mMix = 100.0;

    // A 3 kHz tone: well above the resting cutoff, inside the swept range.
    const auto quiet = run<EnvelopeFilterChannelState, EnvelopeFilterSettings, EnvelopeFilterDsp>(s, sine(3000.0, 0.01, 24000));
    const auto loud = run<EnvelopeFilterChannelState, EnvelopeFilterSettings, EnvelopeFilterDsp>(s, sine(3000.0, 0.5, 24000));
    const double quietGain = rms(quiet, 12000, 24000) / (0.01 / std::sqrt(2.0));
    const double loudGain = rms(loud, 12000, 24000) / (0.5 / std::sqrt(2.0));
    EXPECT_LT(quietGain, 0.1);   // filtered away
    EXPECT_GT(loudGain, 0.4);    // the envelope pushed the cutoff past it
    EXPECT_TRUE(allFinite(loud));
}

TEST(DawEnvelopeFilterDsp, CutoffSpansTheRange)
{
    EnvelopeFilterSettings s;
    s.mBaseFreq = 250.0;
    s.mRange = 3.0;
    EXPECT_NEAR(EnvelopeFilterDsp::cutoffFor(s, 0.0, kRate), 250.0, 1e-6);
    EXPECT_NEAR(EnvelopeFilterDsp::cutoffFor(s, 1.0, kRate), 2000.0, 1e-6);
    s.mDown = true;
    EXPECT_NEAR(EnvelopeFilterDsp::cutoffFor(s, 0.0, kRate), 2000.0, 1e-6);
    EXPECT_NEAR(EnvelopeFilterDsp::cutoffFor(s, 1.0, kRate), 250.0, 1e-6);
}

TEST(DawEnvelopeFilterDsp, MaxResonanceStaysBounded)
{
    for (int mode = 0; mode < EnvelopeFilterSettings::NumModes; ++mode) {
        EnvelopeFilterSettings s;
        s.mMode = mode;
        s.mResonance = 15.0;
        s.mSensitivity = 100.0;
        const auto out = run<EnvelopeFilterChannelState, EnvelopeFilterSettings, EnvelopeFilterDsp>(s, sine(330.0, 0.9, 48000));
        EXPECT_TRUE(allFinite(out)) << mode;
        for (float v : out) {
            ASSERT_LT(std::fabs(v), 8.0f) << mode;
        }
    }
}

TEST(DawGateDsp, SilencesQuietAndPassesLoud)
{
    GateSettings s;
    s.mThreshold = -30.0;
    s.mFloor = -80.0;        // fully closed
    s.mHold = 10.0;
    s.mRelease = 20.0;

    // 0.5 s loud (-6 dB), then 0.5 s quiet (-50 dB).
    std::vector<float> in = sine(440.0, 0.5, 24000);
    const auto tail = sine(440.0, 0.00316, 24000);
    in.insert(in.end(), tail.begin(), tail.end());
    const auto out = run<GateChannelState, GateSettings, GateDsp>(s, in);

    EXPECT_NEAR(rms(out, 4800, 24000), rms(in, 4800, 24000), 0.01);   // open: untouched
    EXPECT_LT(rms(out, 24000 + 9600, 48000), 1e-5);                   // closed: silent
}

TEST(DawGateDsp, FloorLeavesSomeSignal)
{
    GateSettings s;
    s.mThreshold = -20.0;
    s.mFloor = -20.0;        // closed = 10 % gain
    const auto in = sine(440.0, 0.01, 48000);   // always below the threshold
    const auto out = run<GateChannelState, GateSettings, GateDsp>(s, in);
    EXPECT_NEAR(rms(out, 24000, 48000) / rms(in, 24000, 48000), 0.1, 0.01);
}

TEST(DawGateDsp, HoldKeepsTheGateOpen)
{
    GateSettings s;
    s.mThreshold = -30.0;
    s.mHold = 200.0;
    s.mRelease = 5.0;
    std::vector<float> in = sine(440.0, 0.5, 4800);
    in.resize(4800 + 24000, 0.0f);
    // A quiet tail right after the burst: still audible during the 200 ms hold, gone after it.
    for (size_t i = 4800; i < in.size(); ++i) {
        in[i] = static_cast<float>(0.001 * std::sin(2.0 * 3.14159265358979323846 * 440.0 * i / kRate));
    }
    const auto out = run<GateChannelState, GateSettings, GateDsp>(s, in);
    EXPECT_GT(rms(out, 4800 + 960, 4800 + 4800), 0.0005);     // 20..100 ms after: held open
    EXPECT_LT(rms(out, 4800 + 19200, 4800 + 24000), 1e-6);    // 400..500 ms after: closed
}

namespace {
struct StereoOut {
    std::vector<float> l, r;
};

StereoOut runOrbit(const OrbitSettings& s, const std::vector<float>& mono, unsigned channels = 2)
{
    OrbitProcessor p;
    p.init(kRate, channels);
    StereoOut o { std::vector<float>(mono.size()), std::vector<float>(mono.size()) };
    for (size_t pos = 0; pos < mono.size(); pos += 512) {
        const size_t n = std::min<size_t>(512, mono.size() - pos);
        const float* in[2] = { mono.data() + pos, mono.data() + pos };
        float* out[2] = { o.l.data() + pos, o.r.data() + pos };
        p.process(s, in, out, n);
    }
    return o;
}
}

TEST(DawOrbitDsp, CircleGoesRightThenLeft)
{
    OrbitSettings s;
    s.mMotion = OrbitSettings::CircleClockwise;
    s.mRate = 1.0;          // one turn per second: right at 0.25 s, left at 0.75 s
    s.mRealism = 70.0;
    const auto o = runOrbit(s, sine(500.0, 0.3, 48000));
    EXPECT_TRUE(allFinite(o.l) && allFinite(o.r));

    const double rightL = rms(o.l, 11000, 13000), rightR = rms(o.r, 11000, 13000);
    const double leftL = rms(o.l, 35000, 37000), leftR = rms(o.r, 35000, 37000);
    const double frontL = rms(o.l, 47000, 48000), frontR = rms(o.r, 47000, 48000);
    EXPECT_GT(rightR, 2.0 * rightL);
    EXPECT_GT(leftL, 2.0 * leftR);
    EXPECT_NEAR(frontL / frontR, 1.0, 0.15);
}

TEST(DawOrbitDsp, PathsStayOnTheSphereAndDepthCentres)
{
    for (int m = 0; m < OrbitSettings::NumMotions; ++m) {
        for (int i = 0; i < 64; ++i) {
            const OrbitPosition p = OrbitProcessor::position(m, i / 64.0, 1.0);
            EXPECT_LE(std::fabs(p.x), 1.0 + 1e-9) << m;
            EXPECT_LE(std::fabs(p.z), 1.0 + 1e-9) << m;
            const OrbitPosition c = OrbitProcessor::position(m, i / 64.0, 0.0);
            EXPECT_NEAR(c.x, 0.0, 1e-9);
            EXPECT_NEAR(c.y, 1.0, 1e-9);   // zero depth = straight ahead
            EXPECT_NEAR(c.z, 0.0, 1e-9);
        }
    }
}

TEST(DawOrbitDsp, ZeroMixIsDryAndMonoWorks)
{
    OrbitSettings s;
    s.mMix = 0.0;
    const auto in = sine(440.0, 0.5, 4096);
    const auto o = runOrbit(s, in);
    for (size_t i = 0; i < in.size(); ++i) {
        ASSERT_FLOAT_EQ(o.l[i], in[i]);
        ASSERT_FLOAT_EQ(o.r[i], in[i]);
    }

    OrbitSettings m;
    m.mMotion = OrbitSettings::OverHead;
    const auto mono = runOrbit(m, sine(440.0, 0.5, 48000), 1);
    EXPECT_TRUE(allFinite(mono.l));
    EXPECT_GT(rms(mono.l, 0, 48000), 0.1);
}

// ---- daw/main: Stereo Tremolo, Auto Pan, Vibrato, Flanger, Chorus

namespace {
template<typename State, typename Settings, typename Dsp>
StereoOut runStereo(const Settings& settings, const std::vector<float>& l, const std::vector<float>& r, unsigned channels = 2)
{
    State state;
    Dsp::init(state, settings, kRate, channels);
    StereoOut o { std::vector<float>(l.size()), std::vector<float>(l.size()) };
    for (size_t pos = 0; pos < l.size(); pos += 512) {
        const size_t n = std::min<size_t>(512, l.size() - pos);
        const float* in[2] = { l.data() + pos, r.data() + pos };
        float* out[2] = { o.l.data() + pos, o.r.data() + pos };
        Dsp::process(state, settings, in, out, n);
    }
    return o;
}

//! Frequencies between successive rising zero crossings
std::vector<double> crossingFrequencies(const std::vector<float>& v, size_t from)
{
    std::vector<double> freqs;
    double last = -1.0;
    for (size_t i = std::max<size_t>(from, 1); i < v.size(); ++i) {
        if (v[i - 1] < 0.0f && v[i] >= 0.0f) {
            const double t = (i - 1) + v[i - 1] / (v[i - 1] - v[i]);
            if (last >= 0.0) {
                freqs.push_back(kRate / (t - last));
            }
            last = t;
        }
    }
    return freqs;
}
}

TEST(DawModulationDsp, LfoShapesStartAtZeroAndPeakAtAQuarter)
{
    using namespace modulation;
    for (int shape = 0; shape < NumShapes; ++shape) {
        EXPECT_NEAR(lfo(shape, 0.0), 0.0, 1e-6) << shape;
        EXPECT_NEAR(lfo(shape, 0.25), 1.0, 1e-3) << shape;
        EXPECT_NEAR(lfo(shape, 0.75), -1.0, 1e-3) << shape;
        for (int i = 0; i < 100; ++i) {
            EXPECT_LE(std::fabs(lfo(shape, i / 100.0)), 1.0f + 1e-6f);
        }
    }
}

TEST(DawModulationDsp, TremoloDepthAndStereoSpread)
{
    const std::vector<float> dc(48000, 0.5f);
    TremoloSettings s;
    s.mRate = 2.0;
    s.mDepth = 100.0;
    s.mSpread = 180.0;
    const auto o = runStereo<TremoloState, TremoloSettings, TremoloDsp>(s, dc, dc);
    const auto [lo, hi] = std::minmax_element(o.l.begin(), o.l.end());
    EXPECT_NEAR(*lo, 0.0f, 0.01f);
    EXPECT_NEAR(*hi, 0.5f, 0.01f);
    // Opposite phase: the two sides add up to the input level
    for (size_t i = 0; i < dc.size(); i += 997) {
        EXPECT_NEAR(o.l[i] + o.r[i], 0.5f, 1e-4f);
    }
    s.mDepth = 0.0;
    const auto flat = runStereo<TremoloState, TremoloSettings, TremoloDsp>(s, dc, dc);
    EXPECT_FLOAT_EQ(*std::min_element(flat.l.begin(), flat.l.end()), 0.5f);
}

TEST(DawModulationDsp, AutoPanGoesRightThenLeftAndLeavesMonoAlone)
{
    float l = 0.0f, r = 0.0f;
    AutoPanDsp::gains(0.0f, l, r);
    EXPECT_NEAR(l, 1.0f, 1e-6f);
    EXPECT_NEAR(r, 1.0f, 1e-6f);
    AutoPanDsp::gains(-1.0f, l, r);
    EXPECT_NEAR(l, 1.0f, 1e-6f);
    EXPECT_NEAR(r, 0.0f, 1e-6f);

    const std::vector<float> dc(48000, 0.5f);
    AutoPanSettings s;
    s.mRate = 1.0;
    s.mDepth = 100.0;
    const auto o = runStereo<AutoPanState, AutoPanSettings, AutoPanDsp>(s, dc, dc);
    EXPECT_LT(o.l[12000], 0.01f);       // a quarter turn: all the way right
    EXPECT_NEAR(o.r[12000], 0.5f, 0.01f);
    EXPECT_NEAR(o.l[36000], 0.5f, 0.01f);
    EXPECT_LT(o.r[36000], 0.01f);

    const auto mono = runStereo<AutoPanState, AutoPanSettings, AutoPanDsp>(s, dc, dc, 1);
    EXPECT_FLOAT_EQ(*std::min_element(mono.l.begin(), mono.l.end()), 0.5f);
}

TEST(DawModulationDsp, VibratoBendsThePitchByItsDepthInCents)
{
    VibratoSettings s;
    s.mRate = 2.0;
    s.mDepth = 50.0;    // 1000 Hz -> about 971..1029 Hz
    const auto in = sine(1000.0, 0.5, 96000);
    const auto o = runStereo<VibratoState, VibratoSettings, VibratoDsp>(s, in, in);
    ASSERT_TRUE(allFinite(o.l));
    const auto freqs = crossingFrequencies(o.l, 4800);
    ASSERT_FALSE(freqs.empty());
    const auto [lo, hi] = std::minmax_element(freqs.begin(), freqs.end());
    EXPECT_NEAR(*hi, 1029.3, 6.0);
    EXPECT_NEAR(*lo, 971.5, 6.0);

    s.mDepth = 0.0;
    const auto steady = runStereo<VibratoState, VibratoSettings, VibratoDsp>(s, in, in);
    const auto f0 = crossingFrequencies(steady.l, 4800);
    const auto [lo0, hi0] = std::minmax_element(f0.begin(), f0.end());
    EXPECT_NEAR(*lo0, 1000.0, 1.0);
    EXPECT_NEAR(*hi0, 1000.0, 1.0);
}

TEST(DawModulationDsp, FlangerSweepRangeStaysBoundedAndZeroMixIsDry)
{
    EXPECT_NEAR(FlangerDsp::delayMs(2.5, 100.0, 1.0f), 10.0, 1e-9);
    EXPECT_NEAR(FlangerDsp::delayMs(2.5, 100.0, -1.0f), 0.625, 1e-9);
    EXPECT_NEAR(FlangerDsp::delayMs(2.5, 0.0, 1.0f), 2.5, 1e-9);

    std::vector<float> noise(96000);
    unsigned seed = 1;
    for (float& x : noise) {
        seed = seed * 1664525u + 1013904223u;
        x = 0.5f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
    }
    for (double fb : { 95.0, -95.0 }) {
        FlangerSettings s;
        s.mFeedback = fb;
        s.mDepth = 100.0;
        s.mDelay = 10.0;
        const auto o = runStereo<FlangerState, FlangerSettings, FlangerDsp>(s, noise, noise);
        ASSERT_TRUE(allFinite(o.l) && allFinite(o.r));
        EXPECT_LT(*std::max_element(o.l.begin(), o.l.end(), [](float a, float b) { return std::fabs(a) < std::fabs(b); }), 20.0f);
    }
    FlangerSettings dry;
    dry.mMix = 0.0;
    const auto d = runStereo<FlangerState, FlangerSettings, FlangerDsp>(dry, noise, noise);
    EXPECT_EQ(d.l, noise);
}

TEST(DawModulationDsp, ChorusKeepsTheLevelAndZeroMixIsDry)
{
    const auto in = sine(440.0, 0.5, 96000);
    for (int voices = 1; voices <= 4; ++voices) {
        ChorusSettings s;
        s.mVoices = voices;
        s.mMix = 100.0;
        const auto o = runStereo<ChorusState, ChorusSettings, ChorusDsp>(s, in, in);
        ASSERT_TRUE(allFinite(o.l) && allFinite(o.r));
        const double ratio = rms(o.l, 9600, 96000) / rms(in, 9600, 96000);
        EXPECT_GT(ratio, 0.4) << voices;
        EXPECT_LT(ratio, 2.1) << voices;
        EXPECT_NE(o.l, o.r) << voices;   // stereo spread makes the sides differ
    }
    ChorusSettings dry;
    dry.mMix = 0.0;
    const auto d = runStereo<ChorusState, ChorusSettings, ChorusDsp>(dry, in, in);
    EXPECT_EQ(d.l, in);
}
