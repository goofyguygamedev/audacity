/*
 * Audacity: A Digital Audio Editor
 */
#include "delayeffect.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "framework/global/types/number.h"

#include "au3-command-parameters/ShuttleAutomation.h"
#include "au3-strings/TranslatableString.h"

using namespace au::effects;

bool au::effects::operator==(const DelaySettings& a, const DelaySettings& b)
{
    return muse::is_equal(a.mTime, b.mTime)
           && muse::is_equal(a.mFeedback, b.mFeedback)
           && muse::is_equal(a.mTone, b.mTone)
           && muse::is_equal(a.mMix, b.mMix);
}

// DSP

void DelayDsp::init(DelayChannelState& s, const DelaySettings& settings, double sampleRate)
{
    s.sampleRate = sampleRate;
    // +4 for the interpolation neighbours and rounding.
    s.buffer.assign(static_cast<size_t>(std::ceil(maxTimeMs / 1000.0 * sampleRate)) + 4, 0.0f);
    s.writePos = 0;
    s.delaySamples = std::clamp(settings.mTime, 1.0, maxTimeMs) / 1000.0 * sampleRate;
    s.lowpass = 0.0f;
}

void DelayDsp::reset(DelayChannelState& s)
{
    std::fill(s.buffer.begin(), s.buffer.end(), 0.0f);
    s.lowpass = 0.0f;
}

void DelayDsp::process(DelayChannelState& s, const DelaySettings& settings, const float* in, float* out, size_t n)
{
    const size_t size = s.buffer.size();
    if (size < 4) {
        std::copy(in, in + n, out);
        return;
    }

    const double target = std::clamp(std::clamp(settings.mTime, 1.0, maxTimeMs) / 1000.0 * s.sampleRate,
                                     1.0, double(size - 3));
    const float feedback = static_cast<float>(std::clamp(settings.mFeedback, 0.0, 95.0) / 100.0);
    const float wet = static_cast<float>(std::clamp(settings.mMix, 0.0, 100.0) / 100.0);
    const float dry = 1.0f - wet;
    const double cutoff = std::clamp(settings.mTone, 20.0, 0.45 * s.sampleRate);
    const float lpCoef = static_cast<float>(1.0 - std::exp(-2.0 * 3.14159265358979323846 * cutoff / s.sampleRate));
    // About 50 ms to glide to a new delay time.
    const double glide = 1.0 - std::exp(-1.0 / (0.05 * s.sampleRate));

    float* buf = s.buffer.data();
    for (size_t i = 0; i < n; ++i) {
        s.delaySamples += (target - s.delaySamples) * glide;

        double readPos = double(s.writePos) - s.delaySamples;
        while (readPos < 0.0) {
            readPos += double(size);
        }
        const size_t i0 = static_cast<size_t>(readPos) % size;
        const size_t i1 = (i0 + 1) % size;
        const float frac = static_cast<float>(readPos - std::floor(readPos));
        const float delayed = buf[i0] + (buf[i1] - buf[i0]) * frac;

        s.lowpass += (delayed - s.lowpass) * lpCoef;
        if (std::fabs(s.lowpass) < 1e-15f) {
            s.lowpass = 0.0f; // avoid denormals in the tail
        }

        buf[s.writePos] = in[i] + s.lowpass * feedback;
        out[i] = in[i] * dry + s.lowpass * wet;

        if (++s.writePos >= size) {
            s.writePos = 0;
        }
    }
}

// Effect

const ComponentInterfaceSymbol DelayEffect::Symbol { TranslatableString("effects/delay", "Feedback Delay") };

DelayEffect::DelayEffect()
{
    SetLinearEffectFlag(true);
}

ComponentInterfaceSymbol DelayEffect::GetSymbol() const
{
    return Symbol;
}

::TranslatableString DelayEffect::GetDescription() const
{
    return TranslatableString("effects/delay", "Repeats the sound with fading echoes");
}

ManualPageID DelayEffect::ManualPage() const
{
    return L"Delay";
}

const EffectParameterMethods& DelayEffect::Parameters() const
{
    static CapturedParameters<DelayEffect, Time, Feedback, Tone, Mix> parameters;
    return parameters;
}

namespace {
const struct
{
    const ::TranslatableString name;
    DelaySettings settings;
} kDelayPresets[] = {
    //                                                       time    fb    tone     mix
    { TranslatableString("effects/delay", "Slapback"),     { 110.0, 0.0, 6000.0, 30.0 } },
    { TranslatableString("effects/delay", "Quarter note at 120 BPM"), { 500.0, 35.0, 8000.0, 30.0 } },
    { TranslatableString("effects/delay", "Eighth note at 120 BPM"),  { 250.0, 40.0, 8000.0, 30.0 } },
    { TranslatableString("effects/delay", "Dark tape echo"), { 380.0, 55.0, 2500.0, 35.0 } },
    { TranslatableString("effects/delay", "Long ambient"),   { 900.0, 70.0, 4000.0, 40.0 } },
};
}

RegistryPaths DelayEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kDelayPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage DelayEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kDelayPresets))) {
        return {};
    }
    GetSettings(settings) = kDelayPresets[id].settings;
    return { nullptr };
}
