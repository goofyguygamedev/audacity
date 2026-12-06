/*
 * Audacity: A Digital Audio Editor
 */
#include "bitcrushereffect.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "framework/global/types/number.h"

#include "au3-command-parameters/ShuttleAutomation.h"
#include "au3-strings/TranslatableString.h"

using namespace au::effects;

bool au::effects::operator==(const BitcrusherSettings& a, const BitcrusherSettings& b)
{
    return muse::is_equal(a.mBits, b.mBits)
           && muse::is_equal(a.mRate, b.mRate)
           && muse::is_equal(a.mMix, b.mMix)
           && muse::is_equal(a.mOutput, b.mOutput);
}

// DSP

void BitcrusherDsp::init(BitcrusherChannelState& s, const BitcrusherSettings&, double sampleRate)
{
    s.sampleRate = sampleRate;
    reset(s);
}

void BitcrusherDsp::reset(BitcrusherChannelState& s)
{
    s.phase = 1.0;
    s.held = 0.0f;
}

void BitcrusherDsp::process(BitcrusherChannelState& s, const BitcrusherSettings& settings, const float* in, float* out,
                            size_t n)
{
    // Fractional bit depths give smooth knob travel: 2^(bits-1) steps per polarity.
    const double bits = std::clamp(settings.mBits, 1.0, 16.0);
    const float steps = static_cast<float>(std::pow(2.0, bits - 1.0));
    const double increment = std::clamp(settings.mRate, 1.0, s.sampleRate) / s.sampleRate;
    const float wet = static_cast<float>(std::clamp(settings.mMix, 0.0, 100.0) / 100.0);
    const float dry = 1.0f - wet;
    const float gain = static_cast<float>(std::pow(10.0, std::clamp(settings.mOutput, -24.0, 12.0) / 20.0));

    for (size_t i = 0; i < n; ++i) {
        // Sample and hold at the reduced rate (no anti-aliasing: the aliasing is the sound).
        s.phase += increment;
        if (s.phase >= 1.0) {
            s.phase -= std::floor(s.phase);
            const float x = std::clamp(in[i], -1.0f, 1.0f);
            s.held = std::round(x * steps) / steps;
        }
        out[i] = (in[i] * dry + s.held * wet) * gain;
    }
}

// Effect

const ComponentInterfaceSymbol BitcrusherEffect::Symbol { TranslatableString("effects/bitcrusher", "Bitcrusher") };

BitcrusherEffect::BitcrusherEffect()
{
    SetLinearEffectFlag(false);
}

ComponentInterfaceSymbol BitcrusherEffect::GetSymbol() const
{
    return Symbol;
}

::TranslatableString BitcrusherEffect::GetDescription() const
{
    return TranslatableString("effects/bitcrusher", "Lo-fi grit from fewer bits and a lower sample rate");
}

ManualPageID BitcrusherEffect::ManualPage() const
{
    return L"Bitcrusher";
}

const EffectParameterMethods& BitcrusherEffect::Parameters() const
{
    static CapturedParameters<BitcrusherEffect, Bits, Rate, Mix, Output> parameters;
    return parameters;
}

namespace {
const struct
{
    const ::TranslatableString name;
    BitcrusherSettings settings;
} kBitcrusherPresets[] = {
    //                                                            bits    rate     mix    out
    { TranslatableString("effects/bitcrusher", "8-bit console"), { 8.0, 22050.0, 100.0, 0.0 } },
    { TranslatableString("effects/bitcrusher", "Old sampler"),   { 12.0, 26040.0, 100.0, 0.0 } },
    { TranslatableString("effects/bitcrusher", "Telephone grit"), { 6.0, 8000.0, 100.0, -3.0 } },
    { TranslatableString("effects/bitcrusher", "Destroyed"),     { 2.0, 2000.0, 100.0, -6.0 } },
    { TranslatableString("effects/bitcrusher", "Subtle crunch"), { 10.0, 32000.0, 40.0, 0.0 } },
};
}

RegistryPaths BitcrusherEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kBitcrusherPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage BitcrusherEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kBitcrusherPresets))) {
        return {};
    }
    GetSettings(settings) = kBitcrusherPresets[id].settings;
    return { nullptr };
}
