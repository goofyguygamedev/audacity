/*
 * Audacity: A Digital Audio Editor
 */
#include "fuzzeffect.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "framework/global/types/number.h"

#include "au3-command-parameters/ShuttleAutomation.h"
#include "au3-strings/TranslatableString.h"

using namespace au::effects;

namespace {
constexpr double kPi = 3.14159265358979323846;

float onePoleCoef(double cutoffHz, double sampleRate)
{
    return static_cast<float>(1.0 - std::exp(-2.0 * kPi * cutoffHz / sampleRate));
}

float highPassR(double cutoffHz, double sampleRate)
{
    return static_cast<float>(std::exp(-2.0 * kPi * cutoffHz / sampleRate));
}

float flushDenormal(float v)
{
    return std::fabs(v) < 1e-15f ? 0.0f : v;
}
}

bool au::effects::operator==(const FuzzSettings& a, const FuzzSettings& b)
{
    return muse::is_equal(a.mFuzz, b.mFuzz)
           && muse::is_equal(a.mTone, b.mTone)
           && muse::is_equal(a.mLevel, b.mLevel)
           && muse::is_equal(a.mMix, b.mMix);
}

// DSP

void FuzzDsp::init(FuzzChannelState& s, const FuzzSettings&, double sampleRate)
{
    s.sampleRate = sampleRate;
    reset(s);
}

void FuzzDsp::reset(FuzzChannelState& s)
{
    s.inHpX = s.inHpY = 0.0f;
    s.dcX = s.dcY = 0.0f;
    s.lowpass = 0.0f;
}

void FuzzDsp::process(FuzzChannelState& s, const FuzzSettings& settings, const float* in, float* out, size_t n)
{
    const double fuzz = std::clamp(settings.mFuzz, 0.0, 100.0) / 100.0;
    // 6 dB at 0 % up to 54 dB at 100 %.
    const float drive = static_cast<float>(std::pow(10.0, (6.0 + 48.0 * fuzz) / 20.0));
    // A small offset makes the clipping asymmetric, which adds the even harmonics a fuzz box has.
    const float bias = static_cast<float>(0.1 + 0.25 * fuzz);
    const float biasOut = std::tanh(bias);
    // Tone: 400 Hz (dark) to 12 kHz (bright), on an exponential scale.
    const double toneHz = 400.0 * std::pow(30.0, std::clamp(settings.mTone, 0.0, 100.0) / 100.0);
    const float lpCoef = onePoleCoef(std::min(toneHz, 0.45 * s.sampleRate), s.sampleRate);
    const float inR = highPassR(80.0, s.sampleRate);
    const float dcR = highPassR(15.0, s.sampleRate);
    const float level = static_cast<float>(std::pow(10.0, std::clamp(settings.mLevel, -30.0, 6.0) / 20.0));
    const float wet = static_cast<float>(std::clamp(settings.mMix, 0.0, 100.0) / 100.0);
    const float dry = 1.0f - wet;

    for (size_t i = 0; i < n; ++i) {
        const float x = in[i];

        // y[n] = x[n] - x[n-1] + R * y[n-1]
        const float hp = x - s.inHpX + inR * s.inHpY;
        s.inHpX = x;
        s.inHpY = flushDenormal(hp);

        // Two clipping stages: tanh saturation, then a harder clip towards a square wave.
        const float sat = std::tanh(hp * drive + bias) - biasOut;
        const float squared = std::clamp(sat * 1.6f, -1.0f, 1.0f);

        const float dc = squared - s.dcX + dcR * s.dcY;
        s.dcX = squared;
        s.dcY = flushDenormal(dc);

        s.lowpass = flushDenormal(s.lowpass + (dc - s.lowpass) * lpCoef);

        out[i] = x * dry + s.lowpass * level * wet;
    }
}

// Effect

const ComponentInterfaceSymbol FuzzEffect::Symbol { TranslatableString("effects/fuzz", "Fuzz") };

FuzzEffect::FuzzEffect()
{
    SetLinearEffectFlag(false);
}

ComponentInterfaceSymbol FuzzEffect::GetSymbol() const
{
    return Symbol;
}

::TranslatableString FuzzEffect::GetDescription() const
{
    return TranslatableString("effects/fuzz", "Thick, buzzy fuzz-box distortion");
}

ManualPageID FuzzEffect::ManualPage() const
{
    return L"Fuzz";
}

const EffectParameterMethods& FuzzEffect::Parameters() const
{
    static CapturedParameters<FuzzEffect, Fuzz, Tone, Level, Mix> parameters;
    return parameters;
}

namespace {
const struct
{
    const ::TranslatableString name;
    FuzzSettings settings;
} kFuzzPresets[] = {
    //                                                    fuzz  tone  level   mix
    { TranslatableString("effects/fuzz", "Vintage buzz"), { 60.0, 40.0, -6.0, 100.0 } },
    { TranslatableString("effects/fuzz", "Wall of fuzz"), { 100.0, 55.0, -9.0, 100.0 } },
    { TranslatableString("effects/fuzz", "Bright and spitty"), { 80.0, 90.0, -10.0, 100.0 } },
    { TranslatableString("effects/fuzz", "Bass fuzz (blended)"), { 75.0, 35.0, -6.0, 50.0 } },
    { TranslatableString("effects/fuzz", "Light hair"), { 20.0, 60.0, -3.0, 100.0 } },
};
}

RegistryPaths FuzzEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kFuzzPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage FuzzEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kFuzzPresets))) {
        return {};
    }
    GetSettings(settings) = kFuzzPresets[id].settings;
    return { nullptr };
}
