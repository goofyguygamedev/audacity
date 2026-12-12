/*
 * Audacity: A Digital Audio Editor
 */
#include "modulationdsp.h"

#include <algorithm>
#include <cmath>

#include "framework/global/types/number.h"

using namespace au::effects;
using namespace au::effects::modulation;

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

double wrap(double phase)
{
    return phase - std::floor(phase);
}

float flushDenormal(float v)
{
    return std::fabs(v) < 1e-15f ? 0.0f : v;
}

double clampRate(double hz, double lo, double hi)
{
    return std::clamp(hz, lo, hi);
}

//! Phase offset of a channel (0 = left, 1 = right) for a spread in degrees
double channelOffset(unsigned channel, double spreadDegrees)
{
    return channel == 0 ? 0.0 : std::clamp(spreadDegrees, 0.0, 180.0) / 360.0;
}

void copyThrough(const float* const* in, float* const* out, unsigned channels, size_t n)
{
    for (unsigned ch = 0; ch < channels; ++ch) {
        if (in[ch] != out[ch]) {
            std::copy(in[ch], in[ch] + n, out[ch]);
        }
    }
}
}

// ---- shared

float modulation::lfo(int shape, double phase)
{
    const double p = wrap(phase);
    switch (shape) {
    case Triangle: {
        const double t = wrap(p + 0.25);
        return static_cast<float>(1.0 - 4.0 * std::fabs(t - 0.5));
    }
    case Square: {
        static const double norm = 1.0 / std::tanh(6.0);
        return static_cast<float>(std::tanh(6.0 * std::sin(kTwoPi * p)) * norm);
    }
    case Sine:
    default:
        return static_cast<float>(std::sin(kTwoPi * p));
    }
}

void DelayLine::allocate(size_t maxDelaySamples)
{
    size_t size = 16;
    while (size < maxDelaySamples + 8) {
        size <<= 1;
    }
    m_buffer.assign(size, 0.0f);
    m_mask = size - 1;
    m_write = 0;
}

void DelayLine::clear()
{
    std::fill(m_buffer.begin(), m_buffer.end(), 0.0f);
    m_write = 0;
}

void DelayLine::push(float x)
{
    if (m_buffer.empty()) {
        return;
    }
    m_buffer[m_write] = x;
    m_write = (m_write + 1) & m_mask;
}

float DelayLine::read(double delay) const
{
    if (m_buffer.empty()) {
        return 0.0f;
    }
    delay = std::clamp(delay, 1.0, static_cast<double>(m_buffer.size() - 4));
    const auto whole = static_cast<size_t>(delay);
    const float frac = static_cast<float>(delay - static_cast<double>(whole));
    // The last pushed sample is at delay 1 (index m_write - 1)
    const auto at = [this](size_t d) { return m_buffer[(m_write - d) & m_mask]; };
    const float y0 = at(whole - 1 == 0 ? 1 : whole - 1); // newer neighbour (delay >= 1)
    const float y1 = at(whole);
    const float y2 = at(whole + 1);
    const float y3 = at(whole + 2);
    // Hermite between y1 (frac 0) and y2 (frac 1)
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * frac + c2) * frac + c1) * frac + y1;
}

float modulation::smoothingCoef(double seconds, double sampleRate)
{
    return static_cast<float>(1.0 - std::exp(-1.0 / std::max(1.0, seconds * sampleRate)));
}

// ---- Tremolo

bool au::effects::operator==(const TremoloSettings& a, const TremoloSettings& b)
{
    return muse::is_equal(a.mRate, b.mRate) && muse::is_equal(a.mDepth, b.mDepth) && a.mShape == b.mShape
           && muse::is_equal(a.mSpread, b.mSpread);
}

void TremoloDsp::init(TremoloState& s, const TremoloSettings&, double sampleRate, unsigned channels)
{
    s.sampleRate = sampleRate;
    s.channels = std::clamp(channels, 1u, 2u);
    reset(s);
}

void TremoloDsp::reset(TremoloState& s)
{
    s.phase = 0.0;
}

float TremoloDsp::gain(float lfoValue, double depthPercent)
{
    const float depth = static_cast<float>(std::clamp(depthPercent, 0.0, 100.0) / 100.0);
    return 1.0f - depth * (0.5f - 0.5f * lfoValue);
}

void TremoloDsp::process(TremoloState& s, const TremoloSettings& settings, const float* const* in, float* const* out, size_t n)
{
    const double step = clampRate(settings.mRate, 0.01, 40.0) / s.sampleRate;
    for (size_t i = 0; i < n; ++i) {
        for (unsigned ch = 0; ch < s.channels; ++ch) {
            const float l = lfo(settings.mShape, s.phase + channelOffset(ch, settings.mSpread));
            out[ch][i] = in[ch][i] * gain(l, settings.mDepth);
        }
        s.phase = wrap(s.phase + step);
    }
}

// ---- Auto Pan

bool au::effects::operator==(const AutoPanSettings& a, const AutoPanSettings& b)
{
    return muse::is_equal(a.mRate, b.mRate) && muse::is_equal(a.mDepth, b.mDepth) && a.mShape == b.mShape;
}

void AutoPanDsp::init(AutoPanState& s, const AutoPanSettings&, double sampleRate, unsigned channels)
{
    s.sampleRate = sampleRate;
    s.channels = std::clamp(channels, 1u, 2u);
    reset(s);
}

void AutoPanDsp::reset(AutoPanState& s)
{
    s.phase = 0.0;
}

void AutoPanDsp::gains(float position, float& left, float& right)
{
    // Equal-power law scaled so the centre is unity; the far side fades out completely
    const double theta = (std::clamp(static_cast<double>(position), -1.0, 1.0) + 1.0) * kPi / 4.0;
    left = static_cast<float>(std::min(1.0, std::sqrt(2.0) * std::cos(theta)));
    right = static_cast<float>(std::min(1.0, std::sqrt(2.0) * std::sin(theta)));
}

void AutoPanDsp::process(AutoPanState& s, const AutoPanSettings& settings, const float* const* in, float* const* out, size_t n)
{
    const double step = clampRate(settings.mRate, 0.01, 40.0) / s.sampleRate;
    if (s.channels < 2) {
        // A mono track has nowhere to pan to: leave it as it is
        copyThrough(in, out, 1, n);
        s.phase = wrap(s.phase + step * static_cast<double>(n));
        return;
    }
    const float depth = static_cast<float>(std::clamp(settings.mDepth, 0.0, 100.0) / 100.0);
    for (size_t i = 0; i < n; ++i) {
        float gl = 1.0f, gr = 1.0f;
        gains(depth * lfo(settings.mShape, s.phase), gl, gr);
        out[0][i] = in[0][i] * gl;
        out[1][i] = in[1][i] * gr;
        s.phase = wrap(s.phase + step);
    }
}

// ---- Vibrato

bool au::effects::operator==(const VibratoSettings& a, const VibratoSettings& b)
{
    return muse::is_equal(a.mRate, b.mRate) && muse::is_equal(a.mDepth, b.mDepth)
           && muse::is_equal(a.mSpread, b.mSpread) && muse::is_equal(a.mMix, b.mMix);
}

double VibratoDsp::swingSeconds(double cents, double rateHz)
{
    // d(t) = A sin(2πft) changes the pitch by a factor of up to 1 + 2πfA
    const double ratio = std::pow(2.0, std::clamp(cents, 0.0, 200.0) / 1200.0) - 1.0;
    return std::min(ratio / (kTwoPi * std::max(0.01, rateHz)), VibratoState::maxSwingSeconds);
}

void VibratoDsp::init(VibratoState& s, const VibratoSettings&, double sampleRate, unsigned channels)
{
    s.sampleRate = sampleRate;
    s.channels = std::clamp(channels, 1u, 2u);
    s.smooth = smoothingCoef(0.02, sampleRate);
    const auto size = static_cast<size_t>(std::ceil((2.0 * VibratoState::maxSwingSeconds + 0.002) * sampleRate)) + 8;
    for (auto& line : s.lines) {
        line.allocate(size);
    }
    reset(s);
}

void VibratoDsp::reset(VibratoState& s)
{
    s.phase = 0.0;
    s.swing = -1.0f;
    for (auto& line : s.lines) {
        line.clear();
    }
}

void VibratoDsp::process(VibratoState& s, const VibratoSettings& settings, const float* const* in, float* const* out, size_t n)
{
    const double rate = clampRate(settings.mRate, 0.05, 20.0);
    const double step = rate / s.sampleRate;
    const auto target = static_cast<float>(swingSeconds(settings.mDepth, rate) * s.sampleRate);
    if (s.swing < 0.0f) {
        s.swing = target;
    }
    const float wet = static_cast<float>(std::clamp(settings.mMix, 0.0, 100.0) / 100.0);
    const float dry = 1.0f - wet;
    const double maxSwing = VibratoState::maxSwingSeconds * s.sampleRate;
    for (size_t i = 0; i < n; ++i) {
        s.swing += (target - s.swing) * s.smooth;
        // Fixed base delay, so changing the depth doesn't bend the pitch
        const double base = maxSwing + 2.0;
        for (unsigned ch = 0; ch < s.channels; ++ch) {
            const float x = in[ch][i];
            s.lines[ch].push(x);
            const double d = base + s.swing * lfo(Sine, s.phase + channelOffset(ch, settings.mSpread));
            out[ch][i] = x * dry + s.lines[ch].read(d) * wet;
        }
        s.phase = wrap(s.phase + step);
    }
}

// ---- Flanger

bool au::effects::operator==(const FlangerSettings& a, const FlangerSettings& b)
{
    return muse::is_equal(a.mDelay, b.mDelay) && muse::is_equal(a.mDepth, b.mDepth)
           && muse::is_equal(a.mRate, b.mRate) && muse::is_equal(a.mFeedback, b.mFeedback)
           && muse::is_equal(a.mSpread, b.mSpread) && muse::is_equal(a.mMix, b.mMix);
}

double FlangerDsp::delayMs(double centreMs, double depthPercent, float lfoValue)
{
    const double depth = std::clamp(depthPercent, 0.0, 100.0) / 100.0;
    return std::clamp(centreMs, 0.1, 20.0) * std::pow(2.0, 2.0 * depth * lfoValue);
}

void FlangerDsp::init(FlangerState& s, const FlangerSettings&, double sampleRate, unsigned channels)
{
    s.sampleRate = sampleRate;
    s.channels = std::clamp(channels, 1u, 2u);
    s.smooth = smoothingCoef(0.05, sampleRate);
    const auto size = static_cast<size_t>(std::ceil(FlangerState::maxDelaySeconds * sampleRate)) + 8;
    for (auto& line : s.lines) {
        line.allocate(size);
    }
    reset(s);
}

void FlangerDsp::reset(FlangerState& s)
{
    s.phase = 0.0;
    s.centre = -1.0f;
    s.last = {};
    for (auto& line : s.lines) {
        line.clear();
    }
}

void FlangerDsp::process(FlangerState& s, const FlangerSettings& settings, const float* const* in, float* const* out, size_t n)
{
    const double step = clampRate(settings.mRate, 0.005, 10.0) / s.sampleRate;
    const auto target = static_cast<float>(std::clamp(settings.mDelay, 0.1, 20.0));
    if (s.centre < 0.0f) {
        s.centre = target;
    }
    const float fb = static_cast<float>(std::clamp(settings.mFeedback, -95.0, 95.0) / 100.0);
    const float wet = static_cast<float>(std::clamp(settings.mMix, 0.0, 100.0) / 100.0);
    const float dry = 1.0f - wet;
    const double msToSamples = s.sampleRate / 1000.0;
    const double maxDelay = FlangerState::maxDelaySeconds * s.sampleRate - 4.0;
    for (size_t i = 0; i < n; ++i) {
        s.centre += (target - s.centre) * s.smooth;
        for (unsigned ch = 0; ch < s.channels; ++ch) {
            const float x = in[ch][i];
            s.lines[ch].push(flushDenormal(x + fb * s.last[ch]));
            const float l = lfo(Sine, s.phase + channelOffset(ch, settings.mSpread));
            const double d = std::clamp(delayMs(s.centre, settings.mDepth, l) * msToSamples, 2.0, maxDelay);
            const float y = s.lines[ch].read(d);
            s.last[ch] = y;
            out[ch][i] = x * dry + y * wet;
        }
        s.phase = wrap(s.phase + step);
    }
}

// ---- Chorus

bool au::effects::operator==(const ChorusSettings& a, const ChorusSettings& b)
{
    return muse::is_equal(a.mVoices, b.mVoices) && muse::is_equal(a.mDelay, b.mDelay)
           && muse::is_equal(a.mDepth, b.mDepth) && muse::is_equal(a.mRate, b.mRate)
           && muse::is_equal(a.mSpread, b.mSpread) && muse::is_equal(a.mMix, b.mMix);
}

void ChorusDsp::init(ChorusState& s, const ChorusSettings&, double sampleRate, unsigned channels)
{
    s.sampleRate = sampleRate;
    s.channels = std::clamp(channels, 1u, 2u);
    s.smooth = smoothingCoef(0.05, sampleRate);
    const auto size = static_cast<size_t>(std::ceil(ChorusState::maxDelaySeconds * sampleRate)) + 8;
    for (auto& line : s.lines) {
        line.allocate(size);
    }
    reset(s);
}

void ChorusDsp::reset(ChorusState& s)
{
    // Voices start spread around the cycle
    for (int v = 0; v < ChorusState::maxVoices; ++v) {
        s.phases[v] = static_cast<double>(v) / ChorusState::maxVoices;
    }
    s.centre = -1.0f;
    for (auto& line : s.lines) {
        line.clear();
    }
}

void ChorusDsp::process(ChorusState& s, const ChorusSettings& settings, const float* const* in, float* const* out, size_t n)
{
    const int voices = std::clamp(static_cast<int>(std::lround(settings.mVoices)), 1, ChorusState::maxVoices);
    const double rate = clampRate(settings.mRate, 0.01, 10.0);
    const auto target = static_cast<float>(std::clamp(settings.mDelay, 2.0, 40.0) * s.sampleRate / 1000.0);
    if (s.centre < 0.0f) {
        s.centre = target;
    }
    const double depth = std::clamp(settings.mDepth, 0.0, 100.0) / 100.0;
    const float voiceGain = 1.0f / std::sqrt(static_cast<float>(voices));
    const float wet = static_cast<float>(std::clamp(settings.mMix, 0.0, 100.0) / 100.0);
    const float dry = 1.0f - wet;
    const double maxDelay = ChorusState::maxDelaySeconds * s.sampleRate - 4.0;
    // Each voice drifts at a slightly different speed, so they never line up for long
    std::array<double, ChorusState::maxVoices> steps {};
    for (int v = 0; v < voices; ++v) {
        steps[v] = rate * (1.0 + 0.11 * v) / s.sampleRate;
    }
    for (size_t i = 0; i < n; ++i) {
        s.centre += (target - s.centre) * s.smooth;
        const double swing = depth * std::min(0.4 * s.centre, 0.006 * s.sampleRate);
        for (unsigned ch = 0; ch < s.channels; ++ch) {
            const float x = in[ch][i];
            s.lines[ch].push(x);
            float sum = 0.0f;
            for (int v = 0; v < voices; ++v) {
                const double d = s.centre + swing * lfo(Sine, s.phases[v] + channelOffset(ch, settings.mSpread));
                sum += s.lines[ch].read(std::clamp(d, 2.0, maxDelay));
            }
            out[ch][i] = x * dry + sum * voiceGain * wet;
        }
        for (int v = 0; v < voices; ++v) {
            s.phases[v] = wrap(s.phases[v] + steps[v]);
        }
    }
}
