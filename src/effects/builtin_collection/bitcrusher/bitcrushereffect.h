/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/simplerealtimeeffect.h"

namespace au::effects {
//! daw/main: lo-fi bit-depth and sample-rate reduction.
struct BitcrusherSettings
{
    static constexpr double bitsDefault = 8.0;
    static constexpr double rateDefault = 11025.0;   // Hz
    static constexpr double mixDefault = 100.0;      // %
    static constexpr double outputDefault = 0.0;     // dB

    double mBits { bitsDefault };
    double mRate { rateDefault };
    double mMix { mixDefault };
    double mOutput { outputDefault };
};

bool operator==(const BitcrusherSettings& a, const BitcrusherSettings& b);
inline bool operator!=(const BitcrusherSettings& a, const BitcrusherSettings& b) { return !(a == b); }

struct BitcrusherChannelState
{
    double sampleRate = 44100.0;
    double phase = 1.0;   // >= 1 takes a new sample
    float held = 0.0f;
};

struct BitcrusherDsp
{
    static void init(BitcrusherChannelState& s, const BitcrusherSettings& settings, double sampleRate);
    static void reset(BitcrusherChannelState& s);
    static void process(BitcrusherChannelState& s, const BitcrusherSettings& settings, const float* in, float* out,
                        size_t n);
};

class BitcrusherEffect : public SimpleRealtimeEffect<BitcrusherSettings, BitcrusherChannelState, BitcrusherDsp>
{
public:
    static const ComponentInterfaceSymbol Symbol;

    BitcrusherEffect();

    ComponentInterfaceSymbol GetSymbol() const override;
    ::TranslatableString GetDescription() const override;
    ManualPageID ManualPage() const override;
    EffectGroup GetGroup() const override { return EffectGroup::DistortionAndModulation; }
    RegistryPaths GetFactoryPresets() const override;
    OptionalMessage LoadFactoryPreset(int id, EffectSettings& settings) const override;

    const EffectParameterMethods& Parameters() const override;

    static constexpr EffectParameter Bits { &BitcrusherSettings::mBits, L"Bits", BitcrusherSettings::bitsDefault, 1.0, 16.0, 1 };
    static constexpr EffectParameter Rate { &BitcrusherSettings::mRate, L"SampleRate", BitcrusherSettings::rateDefault, 200.0, 48000.0, 1 };
    static constexpr EffectParameter Mix { &BitcrusherSettings::mMix, L"Mix", BitcrusherSettings::mixDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Output { &BitcrusherSettings::mOutput, L"Output", BitcrusherSettings::outputDefault, -24.0, 12.0, 1 };
};
}
