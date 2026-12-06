/*
 * Audacity: A Digital Audio Editor
 */
#include "envelopefiltereffect.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "framework/global/types/number.h"

#include "au3-command-parameters/ShuttleAutomation.h"
#include "au3-strings/TranslatableString.h"

using namespace au::effects;

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr unsigned kCoefInterval = 8;   // samples between filter coefficient updates

float flushDenormal(float v)
{
    return std::fabs(v) < 1e-15f ? 0.0f : v;
}

float timeCoef(double ms, double sampleRate)
{
    return static_cast<float>(std::exp(-1.0 / (std::max(ms, 0.01) * 0.001 * sampleRate)));
}
}

bool au::effects::operator==(const EnvelopeFilterSettings& a, const EnvelopeFilterSettings& b)
{
    return a.mMode == b.mMode
           && muse::is_equal(a.mSensitivity, b.mSensitivity)
           && muse::is_equal(a.mBaseFreq, b.mBaseFreq)
           && muse::is_equal(a.mRange, b.mRange)
           && muse::is_equal(a.mResonance, b.mResonance)
           && muse::is_equal(a.mAttack, b.mAttack)
           && muse::is_equal(a.mRelease, b.mRelease)
           && muse::is_equal(a.mMix, b.mMix)
           && a.mDown == b.mDown;
}

// DSP

double EnvelopeFilterDsp::cutoffFor(const EnvelopeFilterSettings& s, double envelopePos, double sampleRate)
{
    const double pos = std::clamp(envelopePos, 0.0, 1.0);
    const double octaves = std::clamp(s.mRange, 0.0, 6.0) * (s.mDown ? 1.0 - pos : pos);
    const double hz = std::clamp(s.mBaseFreq, 20.0, 20000.0) * std::pow(2.0, octaves);
    return std::clamp(hz, 20.0, 0.45 * sampleRate);
}

void EnvelopeFilterDsp::init(EnvelopeFilterChannelState& s, const EnvelopeFilterSettings&, double sampleRate)
{
    s.sampleRate = sampleRate;
    reset(s);
}

void EnvelopeFilterDsp::reset(EnvelopeFilterChannelState& s)
{
    s.envelope = 0.0f;
    s.ic1 = s.ic2 = 0.0f;
    s.coefCountdown = 0;
}

void EnvelopeFilterDsp::process(EnvelopeFilterChannelState& s, const EnvelopeFilterSettings& settings, const float* in,
                                float* out, size_t n)
{
    const float attack = timeCoef(settings.mAttack, s.sampleRate);
    const float release = timeCoef(settings.mRelease, s.sampleRate);
    // Sensitivity 0..100 % = -12..+36 dB of gain into the envelope follower.
    const float sens = static_cast<float>(std::pow(10.0, (-12.0 + 48.0 * std::clamp(settings.mSensitivity, 0.0, 100.0) / 100.0) / 20.0));
    const double q = std::clamp(settings.mResonance, 0.5, 15.0);
    const float k = static_cast<float>(1.0 / q);
    // Low- and high-pass peak at about Q near the cutoff; keep resonant settings from jumping in level.
    const float resonanceComp = static_cast<float>(1.0 / std::sqrt(std::max(1.0, q)));
    const int mode = std::clamp(settings.mMode, 0, int(EnvelopeFilterSettings::NumModes) - 1);
    const float wet = static_cast<float>(std::clamp(settings.mMix, 0.0, 100.0) / 100.0);
    const float dry = 1.0f - wet;

    for (size_t i = 0; i < n; ++i) {
        const float x = in[i];

        const float rect = std::fabs(x);
        const float c = rect > s.envelope ? attack : release;
        s.envelope = flushDenormal(c * s.envelope + (1.0f - c) * rect);

        if (s.coefCountdown == 0) {
            s.coefCountdown = kCoefInterval;
            const double pos = std::min(1.0f, s.envelope * sens);
            s.cutoff = static_cast<float>(cutoffFor(settings, pos, s.sampleRate));
            // Topology-preserving state-variable filter (Simper / Zavalishin).
            const float g = static_cast<float>(std::tan(kPi * s.cutoff / s.sampleRate));
            s.k = k;
            s.a1 = 1.0f / (1.0f + g * (g + k));
            s.a2 = g * s.a1;
            s.a3 = g * s.a2;
        }
        --s.coefCountdown;

        const float v3 = x - s.ic2;
        const float v1 = s.a1 * s.ic1 + s.a2 * v3;
        const float v2 = s.ic2 + s.a2 * s.ic1 + s.a3 * v3;
        s.ic1 = flushDenormal(2.0f * v1 - s.ic1);
        s.ic2 = flushDenormal(2.0f * v2 - s.ic2);

        float y;
        switch (mode) {
        case EnvelopeFilterSettings::LowPass:
            y = v2 * resonanceComp;
            break;
        case EnvelopeFilterSettings::HighPass:
            y = (x - s.k * v1 - v2) * resonanceComp;
            break;
        default:
            y = s.k * v1;   // unity gain at the peak
            break;
        }
        out[i] = x * dry + y * wet;
    }

    if (s.monitor) {
        s.monitor->level.store(std::min(1.0f, s.envelope * sens), std::memory_order_relaxed);
        s.monitor->value.store(s.cutoff, std::memory_order_relaxed);
        s.monitor->updates.fetch_add(1, std::memory_order_relaxed);
    }
}

// Effect

const ComponentInterfaceSymbol EnvelopeFilterEffect::Symbol { TranslatableString("effects/envelopefilter", "Envelope Filter") };

EnvelopeFilterEffect::EnvelopeFilterEffect()
{
    SetLinearEffectFlag(false);
}

ComponentInterfaceSymbol EnvelopeFilterEffect::GetSymbol() const
{
    return Symbol;
}

::TranslatableString EnvelopeFilterEffect::GetDescription() const
{
    return TranslatableString("effects/envelopefilter", "Auto-wah: the input's loudness sweeps a resonant filter");
}

ManualPageID EnvelopeFilterEffect::ManualPage() const
{
    return L"Envelope_Filter";
}

const EffectParameterMethods& EnvelopeFilterEffect::Parameters() const
{
    static CapturedParameters<EnvelopeFilterEffect, Mode, Sensitivity, BaseFreq, Range, Resonance, Attack, Release, Mix, Down>
    parameters;
    return parameters;
}

namespace {
using S = EnvelopeFilterSettings;
const struct
{
    const ::TranslatableString name;
    EnvelopeFilterSettings settings;
} kEnvelopeFilterPresets[] = {
    //                                                                mode         sens   freq   range  Q     att   rel    mix    down
    { TranslatableString("effects/envelopefilter", "Funky auto-wah"),  { S::BandPass, 55.0, 300.0, 3.5, 6.0, 8.0, 120.0, 100.0, false } },
    { TranslatableString("effects/envelopefilter", "Quack bass"),      { S::LowPass, 60.0, 120.0, 4.0, 8.0, 5.0, 180.0, 100.0, false } },
    { TranslatableString("effects/envelopefilter", "Slow synth sweep"), { S::LowPass, 50.0, 200.0, 5.0, 4.0, 80.0, 900.0, 100.0, false } },
    { TranslatableString("effects/envelopefilter", "Downward duck"),    { S::LowPass, 55.0, 400.0, 4.0, 3.0, 5.0, 250.0, 100.0, true } },
    { TranslatableString("effects/envelopefilter", "Airy high-pass"),   { S::HighPass, 45.0, 150.0, 4.0, 2.0, 10.0, 200.0, 70.0, false } },
};
}

RegistryPaths EnvelopeFilterEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kEnvelopeFilterPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage EnvelopeFilterEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kEnvelopeFilterPresets))) {
        return {};
    }
    GetSettings(settings) = kEnvelopeFilterPresets[id].settings;
    return { nullptr };
}
