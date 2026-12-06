/*
 * Audacity: A Digital Audio Editor
 */
#include "orbiteffect.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "framework/global/types/number.h"

#include "au3-command-parameters/ShuttleAutomation.h"
#include "au3-strings/TranslatableString.h"

using namespace au::effects;

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr unsigned kCueInterval = 16;          // samples between cue updates
constexpr double kMaxItdSeconds = 0.00066;     // about the width of a head
constexpr float kDelaySmoothing = 0.002f;      // per sample, so ITD changes don't click

float onePoleCoef(double hz, double sampleRate)
{
    return static_cast<float>(1.0 - std::exp(-kTwoPi * std::min(hz, 0.45 * sampleRate) / sampleRate));
}

float flushDenormal(float v)
{
    return std::fabs(v) < 1e-15f ? 0.0f : v;
}
}

bool au::effects::operator==(const OrbitSettings& a, const OrbitSettings& b)
{
    return a.mMotion == b.mMotion
           && muse::is_equal(a.mRate, b.mRate)
           && muse::is_equal(a.mDepth, b.mDepth)
           && muse::is_equal(a.mRealism, b.mRealism)
           && muse::is_equal(a.mStart, b.mStart)
           && muse::is_equal(a.mMix, b.mMix);
}

// Paths

OrbitPosition OrbitProcessor::position(int motion, double phase, double depth)
{
    const double a = kTwoPi * (phase - std::floor(phase));
    const double d = std::clamp(depth, 0.0, 1.0);
    OrbitPosition p;
    switch (motion) {
    case OrbitSettings::CircleCounterClockwise:
        p = { -std::sin(a), std::cos(a), 0.0 };
        break;
    case OrbitSettings::PingPong:
        p = { std::sin(a), std::fabs(std::cos(a)), 0.0 };
        break;
    case OrbitSettings::FrontBack:
        p = { 0.0, std::cos(a), 0.0 };
        break;
    case OrbitSettings::UpDown:
        p = { 0.0, std::fabs(std::cos(a)), std::sin(a) };
        break;
    case OrbitSettings::OverHead:
        // Ear to ear in an arc over the top, and back.
        p = { std::cos(a), 0.0, std::fabs(std::sin(a)) };
        break;
    case OrbitSettings::FigureEight:
        // From the front out to the back-right corner, back to the front, then out to the back-left.
        p = { std::sin(a), std::cos(2.0 * a), 0.0 };
        break;
    case OrbitSettings::CircleClockwise:
    default:
        p = { std::sin(a), std::cos(a), 0.0 };
        break;
    }
    // Less depth pulls the path towards straight ahead.
    p.x *= d;
    p.z *= d;
    p.y = 1.0 - d * (1.0 - p.y);
    return p;
}

// Processor

void OrbitProcessor::init(double sampleRate, unsigned numChannels)
{
    m_sampleRate = sampleRate;
    m_numChannels = std::max(1u, std::min(2u, numChannels));
    m_phase = 0.0;
    m_started = false;
    reset();
}

void OrbitProcessor::reset()
{
    m_delayL.fill(0.0f);
    m_writePos = 0;
    m_lpL = m_lpR = 0.0f;
    m_tiltLowL = m_tiltLowR = 0.0f;
    m_countdown = 0;
}

void OrbitProcessor::updateCues(const OrbitSettings& s)
{
    const double r = std::clamp(s.mRealism, 0.0, 100.0) / 100.0;
    m_pos = position(s.mMotion, m_phase + std::clamp(s.mStart, 0.0, 360.0) / 360.0, s.mDepth / 100.0);
    const double x = std::clamp(m_pos.x, -1.0, 1.0);
    const double ax = std::fabs(x);

    // Equal-power pan, unity in the middle. With more realism the far ear keeps some level, as with a real head.
    const double pan = x * (1.0 - 0.3 * r);
    const double angle = (pan + 1.0) * kPi / 4.0;
    const double behind = std::max(0.0, -m_pos.y) * r;
    const double level = std::sqrt(2.0) * (1.0 - 0.25 * behind);
    m_gainL = static_cast<float>(std::cos(angle) * level);
    m_gainR = static_cast<float>(std::sin(angle) * level);

    // The far ear hears the sound later and duller.
    const float itd = static_cast<float>(kMaxItdSeconds * ax * r * m_sampleRate);
    m_delaySamplesL = x > 0 ? itd : 0.0f;
    m_delaySamplesR = x < 0 ? itd : 0.0f;
    const double farHz = 18000.0 * std::pow(1500.0 / 18000.0, ax * r);
    const double rearScale = std::pow(4000.0 / 18000.0, behind);
    m_shadowCoefL = onePoleCoef((x > 0 ? farHz : 18000.0) * rearScale, m_sampleRate);
    m_shadowCoefR = onePoleCoef((x < 0 ? farHz : 18000.0) * rearScale, m_sampleRate);

    // Above sounds brighter, below darker.
    m_tiltHigh = static_cast<float>(std::clamp(1.0 + 0.6 * m_pos.z * r, 0.35, 1.6));
    m_tiltCoef = onePoleCoef(1200.0, m_sampleRate);
}

void OrbitProcessor::process(const OrbitSettings& s, const float* const* in, float* const* out, size_t n)
{
    const double increment = std::clamp(s.mRate, 0.0, 20.0) / m_sampleRate;
    const float wet = static_cast<float>(std::clamp(s.mMix, 0.0, 100.0) / 100.0);
    const float dry = 1.0f - wet;
    const bool stereo = m_numChannels >= 2;

    if (!m_started) {
        m_started = true;
        updateCues(s);
        m_curDelayL = m_delaySamplesL;
        m_curDelayR = m_delaySamplesR;
    }

    for (size_t i = 0; i < n; ++i) {
        if (m_countdown == 0) {
            m_countdown = kCueInterval;
            updateCues(s);
        }
        --m_countdown;

        const float inL = in[0][i];
        const float inR = stereo ? in[1][i] : inL;
        const float source = stereo ? 0.5f * (inL + inR) : inL;

        m_delayL[m_writePos] = source;

        m_curDelayL += (m_delaySamplesL - m_curDelayL) * kDelaySmoothing;
        m_curDelayR += (m_delaySamplesR - m_curDelayR) * kDelaySmoothing;

        // Fractional read `delay` samples behind the sample just written.
        auto readDelay = [this](float delay) {
            double pos = double(m_writePos) - double(delay);
            if (pos < 0.0) {
                pos += double(kDelaySize);
            }
            const double base = std::floor(pos);
            const size_t i0 = static_cast<size_t>(base) % kDelaySize;
            const size_t i1 = (i0 + 1) % kDelaySize;
            const float frac = static_cast<float>(pos - base);
            return m_delayL[i0] + (m_delayL[i1] - m_delayL[i0]) * frac;
        };
        const float sL = readDelay(m_curDelayL);
        const float sR = readDelay(m_curDelayR);
        m_writePos = (m_writePos + 1) % kDelaySize;

        m_lpL = flushDenormal(m_lpL + (sL - m_lpL) * m_shadowCoefL);
        m_lpR = flushDenormal(m_lpR + (sR - m_lpR) * m_shadowCoefR);
        m_tiltLowL = flushDenormal(m_tiltLowL + (m_lpL - m_tiltLowL) * m_tiltCoef);
        m_tiltLowR = flushDenormal(m_tiltLowR + (m_lpR - m_tiltLowR) * m_tiltCoef);
        const float yL = (m_tiltLowL + (m_lpL - m_tiltLowL) * m_tiltHigh) * m_gainL;
        const float yR = (m_tiltLowR + (m_lpR - m_tiltLowR) * m_tiltHigh) * m_gainR;

        if (stereo) {
            out[0][i] = inL * dry + yL * wet;
            out[1][i] = inR * dry + yR * wet;
        } else {
            // A mono track can't move left/right; it keeps the front/back and height colouring.
            out[0][i] = inL * dry + 0.5f * (yL + yR) * wet;
        }

        m_phase += increment;
        if (m_phase >= 1.0) {
            m_phase -= std::floor(m_phase);
        }
    }

    if (monitor) {
        monitor->value.store(static_cast<float>(m_pos.x), std::memory_order_relaxed);
        monitor->level.store(static_cast<float>(m_pos.y), std::memory_order_relaxed);
        monitor->extra.store(static_cast<float>(m_pos.z), std::memory_order_relaxed);
        monitor->updates.fetch_add(1, std::memory_order_relaxed);
    }
}

// Instance

bool OrbitEffect::Instance::ProcessInitialize(EffectSettings&, double sampleRate, ChannelNames chanMap)
{
    const bool stereo = chanMap && chanMap[0] != ChannelNameEOL && chanMap[1] == ChannelNameFrontRight;
    mMaster.init(sampleRate, stereo ? 2 : 1);
    mMaster.monitor = &mMonitor;
    return true;
}

size_t OrbitEffect::Instance::ProcessBlock(EffectSettings& settings, const float* const* inBlock, float* const* outBlock,
                                           size_t blockLen)
{
    mMaster.process(GetSettings(settings), inBlock, outBlock, blockLen);
    return blockLen;
}

bool OrbitEffect::Instance::RealtimeInitialize(EffectSettings&, double, size_t)
{
    SetBlockSize(512);
    mSlaves.clear();
    return true;
}

bool OrbitEffect::Instance::RealtimeAddProcessor(EffectSettings&, EffectOutputs*, unsigned numChannels, float sampleRate)
{
    OrbitProcessor p;
    p.init(sampleRate, numChannels);
    p.monitor = &mMonitor;
    mSlaves.push_back(p);
    return true;
}

bool OrbitEffect::Instance::RealtimeFinalize(EffectSettings&) noexcept
{
    mSlaves.clear();
    return true;
}

bool OrbitEffect::Instance::RealtimeSuspend()
{
    for (OrbitProcessor& p : mSlaves) {
        p.reset();
    }
    return true;
}

size_t OrbitEffect::Instance::RealtimeProcess(size_t group, EffectSettings& settings, const float* const* inbuf,
                                              float* const* outbuf, size_t numSamples)
{
    if (group >= mSlaves.size()) {
        return 0;
    }
    mSlaves[group].process(GetSettings(settings), inbuf, outbuf, numSamples);
    return numSamples;
}

// Effect

const ComponentInterfaceSymbol OrbitEffect::Symbol { TranslatableString("effects/orbit", "Orbit") };

OrbitEffect::OrbitEffect()
{
    SetLinearEffectFlag(false);
}

std::shared_ptr<::EffectInstance> OrbitEffect::MakeInstance() const
{
    return std::make_shared<Instance>(*this);
}

ComponentInterfaceSymbol OrbitEffect::GetSymbol() const
{
    return Symbol;
}

::TranslatableString OrbitEffect::GetDescription() const
{
    return TranslatableString("effects/orbit", "Moves the sound around your head (best on headphones)");
}

ManualPageID OrbitEffect::ManualPage() const
{
    return L"Orbit";
}

const EffectParameterMethods& OrbitEffect::Parameters() const
{
    static CapturedParameters<OrbitEffect, Motion, Rate, Depth, Realism, Start, Mix> parameters;
    return parameters;
}

namespace {
using S = OrbitSettings;
const struct
{
    const ::TranslatableString name;
    OrbitSettings settings;
} kOrbitPresets[] = {
    //                                                             motion                 rate  depth  real  start  mix
    { TranslatableString("effects/orbit", "Slow halo"),           { S::CircleClockwise, 0.1, 100.0, 80.0, 0.0, 100.0 } },
    { TranslatableString("effects/orbit", "Spinning (fast)"),     { S::CircleClockwise, 2.0, 100.0, 70.0, 0.0, 100.0 } },
    { TranslatableString("effects/orbit", "Ping-pong per beat at 120 BPM"), { S::PingPong, 0.5, 100.0, 60.0, 0.0, 100.0 } },
    { TranslatableString("effects/orbit", "Gentle stereo drift"), { S::PingPong, 0.08, 50.0, 40.0, 0.0, 100.0 } },
    { TranslatableString("effects/orbit", "Over the head"),       { S::OverHead, 0.15, 100.0, 90.0, 0.0, 100.0 } },
    { TranslatableString("effects/orbit", "Rise and fall"),       { S::UpDown, 0.2, 100.0, 100.0, 0.0, 100.0 } },
};
}

RegistryPaths OrbitEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kOrbitPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage OrbitEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kOrbitPresets))) {
        return {};
    }
    GetSettings(settings) = kOrbitPresets[id].settings;
    return { nullptr };
}
