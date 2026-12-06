/*
 * Audacity: A Digital Audio Editor
 */
#include "gateeffect.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "framework/global/types/number.h"

#include "au3-command-parameters/ShuttleAutomation.h"
#include "au3-strings/TranslatableString.h"

using namespace au::effects;

namespace {
float timeCoef(double ms, double sampleRate)
{
    return static_cast<float>(std::exp(-1.0 / (std::max(ms, 0.01) * 0.001 * sampleRate)));
}

float dbToLinear(double db)
{
    return static_cast<float>(std::pow(10.0, db / 20.0));
}
}

bool au::effects::operator==(const GateSettings& a, const GateSettings& b)
{
    return muse::is_equal(a.mThreshold, b.mThreshold)
           && muse::is_equal(a.mFloor, b.mFloor)
           && muse::is_equal(a.mAttack, b.mAttack)
           && muse::is_equal(a.mHold, b.mHold)
           && muse::is_equal(a.mRelease, b.mRelease)
           && muse::is_equal(a.mHysteresis, b.mHysteresis);
}

// DSP

void GateDsp::init(GateChannelState& s, const GateSettings&, double sampleRate)
{
    s.sampleRate = sampleRate;
    reset(s);
}

void GateDsp::reset(GateChannelState& s)
{
    s.detector = 0.0f;
    s.gain = 0.0f;
    s.open = false;
    s.holdLeft = 0;
}

void GateDsp::process(GateChannelState& s, const GateSettings& settings, const float* in, float* out, size_t n)
{
    const float openLevel = dbToLinear(std::clamp(settings.mThreshold, -80.0, 0.0));
    const float closeLevel = dbToLinear(std::clamp(settings.mThreshold - std::clamp(settings.mHysteresis, 0.0, 20.0), -100.0, 0.0));
    // -80 dB on the knob means fully closed.
    const float floorGain = settings.mFloor <= -79.5 ? 0.0f : dbToLinear(std::clamp(settings.mFloor, -80.0, 0.0));
    const float attack = timeCoef(settings.mAttack, s.sampleRate);
    const float release = timeCoef(settings.mRelease, s.sampleRate);
    const size_t holdSamples = static_cast<size_t>(std::clamp(settings.mHold, 0.0, 1000.0) * 0.001 * s.sampleRate);
    // The detector follows peaks instantly and falls over ~10 ms, so the gate reacts to the waveform's envelope.
    const float detectorFall = timeCoef(10.0, s.sampleRate);

    s.gain = std::max(s.gain, floorGain);
    s.blockPeak = 0.0f;

    for (size_t i = 0; i < n; ++i) {
        const float x = in[i];
        const float rect = std::fabs(x);
        s.detector = rect > s.detector ? rect : s.detector * detectorFall;
        s.blockPeak = std::max(s.blockPeak, rect);

        if (s.detector >= openLevel) {
            s.open = true;
            s.holdLeft = holdSamples;
        } else if (s.open && s.detector < closeLevel) {
            if (s.holdLeft > 0) {
                --s.holdLeft;
            } else {
                s.open = false;
            }
        }

        const float target = s.open ? 1.0f : floorGain;
        const float c = target > s.gain ? attack : release;
        s.gain = target + (s.gain - target) * c;
        if (s.gain < 1e-9f) {
            s.gain = 0.0f;
        }
        out[i] = x * s.gain;
    }

    if (s.monitor) {
        s.monitor->level.store(s.blockPeak, std::memory_order_relaxed);
        s.monitor->value.store(s.gain, std::memory_order_relaxed);
        s.monitor->updates.fetch_add(1, std::memory_order_relaxed);
    }
}

// Effect

const ComponentInterfaceSymbol GateEffect::Symbol { TranslatableString("effects/gate", "Gate") };

GateEffect::GateEffect()
{
    SetLinearEffectFlag(false);
}

ComponentInterfaceSymbol GateEffect::GetSymbol() const
{
    return Symbol;
}

::TranslatableString GateEffect::GetDescription() const
{
    return TranslatableString("effects/gate", "Noise gate: silences the signal when it falls below a threshold");
}

ManualPageID GateEffect::ManualPage() const
{
    return L"Noise_Gate";
}

const EffectParameterMethods& GateEffect::Parameters() const
{
    static CapturedParameters<GateEffect, Threshold, Floor, Attack, Hold, Release, Hysteresis> parameters;
    return parameters;
}

namespace {
const struct
{
    const ::TranslatableString name;
    GateSettings settings;
} kGatePresets[] = {
    //                                                       thr    floor  att  hold   rel    hyst
    { TranslatableString("effects/gate", "Vocal cleanup"),   { -45.0, -25.0, 2.0, 80.0, 200.0, 4.0 } },
    { TranslatableString("effects/gate", "Tight drums"),     { -30.0, -80.0, 0.5, 20.0, 60.0, 3.0 } },
    { TranslatableString("effects/gate", "Guitar amp hiss"), { -50.0, -80.0, 1.0, 60.0, 150.0, 6.0 } },
    { TranslatableString("effects/gate", "Gentle downward"), { -40.0, -12.0, 5.0, 100.0, 400.0, 4.0 } },
    { TranslatableString("effects/gate", "Choppy trance gate"), { -20.0, -80.0, 0.1, 0.0, 10.0, 0.0 } },
};
}

RegistryPaths GateEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kGatePresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage GateEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kGatePresets))) {
        return {};
    }
    GetSettings(settings) = kGatePresets[id].settings;
    return { nullptr };
}
