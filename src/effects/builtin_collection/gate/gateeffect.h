/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/simplerealtimeeffect.h"

namespace au::effects {
//! daw/main: a realtime noise gate. Named "Gate" because the Nyquist "Noise Gate" (destructive only) exists.
struct GateSettings
{
    static constexpr double thresholdDefault = -40.0;  // dB
    static constexpr double floorDefault = -80.0;      // dB of gain while closed (-80 = silent)
    static constexpr double attackDefault = 1.0;       // ms
    static constexpr double holdDefault = 50.0;        // ms
    static constexpr double releaseDefault = 150.0;    // ms
    static constexpr double hysteresisDefault = 4.0;   // dB: closes this far below the threshold

    double mThreshold { thresholdDefault };
    double mFloor { floorDefault };
    double mAttack { attackDefault };
    double mHold { holdDefault };
    double mRelease { releaseDefault };
    double mHysteresis { hysteresisDefault };
};

bool operator==(const GateSettings& a, const GateSettings& b);
inline bool operator!=(const GateSettings& a, const GateSettings& b) { return !(a == b); }

struct GateChannelState
{
    double sampleRate = 44100.0;
    float detector = 0.0f;      // peak envelope of the input
    float gain = 0.0f;          // smoothed gain, floor..1
    bool open = false;
    size_t holdLeft = 0;        // samples until the gate may close
    float blockPeak = 0.0f;
    EffectMonitor* monitor = nullptr;   // set by SimpleRealtimeEffect
};

struct GateDsp
{
    static void init(GateChannelState& s, const GateSettings& settings, double sampleRate);
    static void reset(GateChannelState& s);
    static void process(GateChannelState& s, const GateSettings& settings, const float* in, float* out, size_t n);
};

class GateEffect : public SimpleRealtimeEffect<GateSettings, GateChannelState, GateDsp>
{
public:
    static const ComponentInterfaceSymbol Symbol;

    GateEffect();

    ComponentInterfaceSymbol GetSymbol() const override;
    ::TranslatableString GetDescription() const override;
    ManualPageID ManualPage() const override;
    EffectGroup GetGroup() const override { return EffectGroup::VolumeAndCompression; }
    RegistryPaths GetFactoryPresets() const override;
    OptionalMessage LoadFactoryPreset(int id, EffectSettings& settings) const override;

    const EffectParameterMethods& Parameters() const override;

    using S = GateSettings;
    static constexpr EffectParameter Threshold { &S::mThreshold, L"Threshold", S::thresholdDefault, -80.0, 0.0, 1 };
    static constexpr EffectParameter Floor { &S::mFloor, L"Floor", S::floorDefault, -80.0, 0.0, 1 };
    static constexpr EffectParameter Attack { &S::mAttack, L"Attack", S::attackDefault, 0.1, 50.0, 1 };
    static constexpr EffectParameter Hold { &S::mHold, L"Hold", S::holdDefault, 0.0, 1000.0, 1 };
    static constexpr EffectParameter Release { &S::mRelease, L"Release", S::releaseDefault, 5.0, 2000.0, 1 };
    static constexpr EffectParameter Hysteresis { &S::mHysteresis, L"Hysteresis", S::hysteresisDefault, 0.0, 20.0, 1 };
};
}
