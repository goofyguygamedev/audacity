/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/simplerealtimeeffect.h"

namespace au::effects {
//! daw/main: envelope filter (auto-wah): the input's loudness sweeps a resonant filter.
struct EnvelopeFilterSettings
{
    enum Mode { LowPass = 0, BandPass, HighPass, NumModes };

    static constexpr int modeDefault = BandPass;
    static constexpr double sensitivityDefault = 50.0;  // %
    static constexpr double baseFreqDefault = 250.0;    // Hz
    static constexpr double rangeDefault = 3.5;         // octaves
    static constexpr double resonanceDefault = 5.0;     // Q
    static constexpr double attackDefault = 10.0;       // ms
    static constexpr double releaseDefault = 150.0;     // ms
    static constexpr double mixDefault = 100.0;         // %
    static constexpr bool downDefault = false;

    int mMode { modeDefault };
    double mSensitivity { sensitivityDefault };
    double mBaseFreq { baseFreqDefault };
    double mRange { rangeDefault };
    double mResonance { resonanceDefault };
    double mAttack { attackDefault };
    double mRelease { releaseDefault };
    double mMix { mixDefault };
    bool mDown { downDefault };
};

bool operator==(const EnvelopeFilterSettings& a, const EnvelopeFilterSettings& b);
inline bool operator!=(const EnvelopeFilterSettings& a, const EnvelopeFilterSettings& b) { return !(a == b); }

struct EnvelopeFilterChannelState
{
    double sampleRate = 44100.0;
    float envelope = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;           // state-variable filter
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 1.0f;
    unsigned coefCountdown = 0;
    float cutoff = 0.0f;
    EffectMonitor* monitor = nullptr;       // set by SimpleRealtimeEffect
};

struct EnvelopeFilterDsp
{
    //! The cutoff for an envelope position 0..1, as the effect and its graph compute it.
    static double cutoffFor(const EnvelopeFilterSettings& s, double envelopePos, double sampleRate);

    static void init(EnvelopeFilterChannelState& s, const EnvelopeFilterSettings& settings, double sampleRate);
    static void reset(EnvelopeFilterChannelState& s);
    static void process(EnvelopeFilterChannelState& s, const EnvelopeFilterSettings& settings, const float* in,
                        float* out, size_t n);
};

class EnvelopeFilterEffect : public SimpleRealtimeEffect<EnvelopeFilterSettings, EnvelopeFilterChannelState,
                                                         EnvelopeFilterDsp>
{
public:
    static const ComponentInterfaceSymbol Symbol;

    EnvelopeFilterEffect();

    ComponentInterfaceSymbol GetSymbol() const override;
    ::TranslatableString GetDescription() const override;
    ManualPageID ManualPage() const override;
    EffectGroup GetGroup() const override { return EffectGroup::DistortionAndModulation; }
    RegistryPaths GetFactoryPresets() const override;
    OptionalMessage LoadFactoryPreset(int id, EffectSettings& settings) const override;

    const EffectParameterMethods& Parameters() const override;

    using S = EnvelopeFilterSettings;
    static constexpr EffectParameter Mode { &S::mMode, L"Mode", S::modeDefault, 0, S::NumModes - 1, 1 };
    static constexpr EffectParameter Sensitivity { &S::mSensitivity, L"Sensitivity", S::sensitivityDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter BaseFreq { &S::mBaseFreq, L"Frequency", S::baseFreqDefault, 40.0, 4000.0, 1 };
    static constexpr EffectParameter Range { &S::mRange, L"Range", S::rangeDefault, 0.0, 6.0, 1 };
    static constexpr EffectParameter Resonance { &S::mResonance, L"Resonance", S::resonanceDefault, 0.5, 15.0, 1 };
    static constexpr EffectParameter Attack { &S::mAttack, L"Attack", S::attackDefault, 1.0, 200.0, 1 };
    static constexpr EffectParameter Release { &S::mRelease, L"Release", S::releaseDefault, 10.0, 2000.0, 1 };
    static constexpr EffectParameter Mix { &S::mMix, L"Mix", S::mixDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Down { &S::mDown, L"SweepDown", S::downDefault, false, true, 1 };
};
}
