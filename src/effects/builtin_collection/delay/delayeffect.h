/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include <vector>

#include "../common/simplerealtimeeffect.h"

namespace au::effects {
//! daw/main: a feedback delay (echo) that works as a track effect, with a high-cut in the repeats.
struct DelaySettings
{
    static constexpr double timeDefault = 350.0;      // ms
    static constexpr double feedbackDefault = 40.0;   // %
    static constexpr double toneDefault = 8000.0;     // Hz, high cut in the feedback path
    static constexpr double mixDefault = 35.0;        // %

    double mTime { timeDefault };
    double mFeedback { feedbackDefault };
    double mTone { toneDefault };
    double mMix { mixDefault };
};

bool operator==(const DelaySettings& a, const DelaySettings& b);
inline bool operator!=(const DelaySettings& a, const DelaySettings& b) { return !(a == b); }

struct DelayChannelState
{
    std::vector<float> buffer;
    size_t writePos = 0;
    double sampleRate = 44100.0;
    double delaySamples = 0.0;   // smoothed towards the target, so time changes glide
    float lowpass = 0.0f;
};

struct DelayDsp
{
    static constexpr double maxTimeMs = 2000.0;

    static void init(DelayChannelState& s, const DelaySettings& settings, double sampleRate);
    static void reset(DelayChannelState& s);
    static void process(DelayChannelState& s, const DelaySettings& settings, const float* in, float* out, size_t n);
};

class DelayEffect : public SimpleRealtimeEffect<DelaySettings, DelayChannelState, DelayDsp>
{
public:
    static const ComponentInterfaceSymbol Symbol;

    DelayEffect();

    ComponentInterfaceSymbol GetSymbol() const override;
    ::TranslatableString GetDescription() const override;
    ManualPageID ManualPage() const override;
    EffectGroup GetGroup() const override { return EffectGroup::DelayAndReverb; }
    RegistryPaths GetFactoryPresets() const override;
    OptionalMessage LoadFactoryPreset(int id, EffectSettings& settings) const override;

    const EffectParameterMethods& Parameters() const override;

    static constexpr EffectParameter Time { &DelaySettings::mTime, L"Time", DelaySettings::timeDefault, 1.0, DelayDsp::maxTimeMs, 1 };
    static constexpr EffectParameter Feedback { &DelaySettings::mFeedback, L"Feedback", DelaySettings::feedbackDefault, 0.0, 95.0, 1 };
    static constexpr EffectParameter Tone { &DelaySettings::mTone, L"Tone", DelaySettings::toneDefault, 200.0, 20000.0, 1 };
    static constexpr EffectParameter Mix { &DelaySettings::mMix, L"Mix", DelaySettings::mixDefault, 0.0, 100.0, 1 };
};
}
