/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/simplerealtimeeffect.h"

namespace au::effects {
//! daw/main: a fuzz box: lots of gain into an asymmetric, nearly square clipper, then a tone control.
struct FuzzSettings
{
    static constexpr double fuzzDefault = 70.0;     // %
    static constexpr double toneDefault = 50.0;     // % (dark .. bright)
    static constexpr double levelDefault = -6.0;    // dB
    static constexpr double mixDefault = 100.0;     // %

    double mFuzz { fuzzDefault };
    double mTone { toneDefault };
    double mLevel { levelDefault };
    double mMix { mixDefault };
};

bool operator==(const FuzzSettings& a, const FuzzSettings& b);
inline bool operator!=(const FuzzSettings& a, const FuzzSettings& b) { return !(a == b); }

struct FuzzChannelState
{
    double sampleRate = 44100.0;
    float inHpX = 0.0f, inHpY = 0.0f;     // input high-pass (tightens the low end before clipping)
    float dcX = 0.0f, dcY = 0.0f;         // DC blocker after the asymmetric clipper
    float lowpass = 0.0f;                 // tone
};

struct FuzzDsp
{
    static void init(FuzzChannelState& s, const FuzzSettings& settings, double sampleRate);
    static void reset(FuzzChannelState& s);
    static void process(FuzzChannelState& s, const FuzzSettings& settings, const float* in, float* out, size_t n);
};

class FuzzEffect : public SimpleRealtimeEffect<FuzzSettings, FuzzChannelState, FuzzDsp>
{
public:
    static const ComponentInterfaceSymbol Symbol;

    FuzzEffect();

    ComponentInterfaceSymbol GetSymbol() const override;
    ::TranslatableString GetDescription() const override;
    ManualPageID ManualPage() const override;
    EffectGroup GetGroup() const override { return EffectGroup::DistortionAndModulation; }
    RegistryPaths GetFactoryPresets() const override;
    OptionalMessage LoadFactoryPreset(int id, EffectSettings& settings) const override;

    const EffectParameterMethods& Parameters() const override;

    static constexpr EffectParameter Fuzz { &FuzzSettings::mFuzz, L"Fuzz", FuzzSettings::fuzzDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Tone { &FuzzSettings::mTone, L"Tone", FuzzSettings::toneDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Level { &FuzzSettings::mLevel, L"Level", FuzzSettings::levelDefault, -30.0, 6.0, 1 };
    static constexpr EffectParameter Mix { &FuzzSettings::mMix, L"Mix", FuzzSettings::mixDefault, 0.0, 100.0, 1 };
};
}
