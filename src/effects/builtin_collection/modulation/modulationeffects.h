/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

// daw/main: Tremolo, Auto Pan, Vibrato, Flanger and Chorus (destructive and as track effects).

#include "../common/stereorealtimeeffect.h"
#include "modulationdsp.h"

namespace au::effects {
#define DAW_MODULATION_EFFECT_COMMON \
public: \
    static const ComponentInterfaceSymbol Symbol; \
    ComponentInterfaceSymbol GetSymbol() const override; \
    ::TranslatableString GetDescription() const override; \
    ManualPageID ManualPage() const override; \
    EffectGroup GetGroup() const override { return EffectGroup::DistortionAndModulation; } \
    RegistryPaths GetFactoryPresets() const override; \
    OptionalMessage LoadFactoryPreset(int id, EffectSettings& settings) const override; \
    const EffectParameterMethods& Parameters() const override;

class TremoloEffect : public StereoRealtimeEffect<TremoloSettings, TremoloState, TremoloDsp>
{
    DAW_MODULATION_EFFECT_COMMON
    using S = TremoloSettings;
    static constexpr EffectParameter Rate { &S::mRate, L"Rate", S::rateDefault, 0.1, 20.0, 1 };
    static constexpr EffectParameter Depth { &S::mDepth, L"Depth", S::depthDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Shape { &S::mShape, L"Shape", S::shapeDefault, 0, modulation::NumShapes - 1, 1 };
    static constexpr EffectParameter Spread { &S::mSpread, L"Spread", S::spreadDefault, 0.0, 180.0, 1 };
};

class AutoPanEffect : public StereoRealtimeEffect<AutoPanSettings, AutoPanState, AutoPanDsp>
{
    DAW_MODULATION_EFFECT_COMMON
    using S = AutoPanSettings;
    static constexpr EffectParameter Rate { &S::mRate, L"Rate", S::rateDefault, 0.05, 20.0, 1 };
    static constexpr EffectParameter Depth { &S::mDepth, L"Depth", S::depthDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Shape { &S::mShape, L"Shape", S::shapeDefault, 0, modulation::NumShapes - 1, 1 };
};

class VibratoEffect : public StereoRealtimeEffect<VibratoSettings, VibratoState, VibratoDsp>
{
    DAW_MODULATION_EFFECT_COMMON
    using S = VibratoSettings;
    static constexpr EffectParameter Rate { &S::mRate, L"Rate", S::rateDefault, 0.1, 14.0, 1 };
    static constexpr EffectParameter Depth { &S::mDepth, L"Depth", S::depthDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Spread { &S::mSpread, L"Spread", S::spreadDefault, 0.0, 180.0, 1 };
    static constexpr EffectParameter Mix { &S::mMix, L"Mix", S::mixDefault, 0.0, 100.0, 1 };
};

class FlangerEffect : public StereoRealtimeEffect<FlangerSettings, FlangerState, FlangerDsp>
{
    DAW_MODULATION_EFFECT_COMMON
    using S = FlangerSettings;
    static constexpr EffectParameter Delay { &S::mDelay, L"Delay", S::delayDefault, 0.2, 10.0, 1 };
    static constexpr EffectParameter Depth { &S::mDepth, L"Depth", S::depthDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Rate { &S::mRate, L"Rate", S::rateDefault, 0.02, 5.0, 1 };
    static constexpr EffectParameter Feedback { &S::mFeedback, L"Feedback", S::feedbackDefault, -95.0, 95.0, 1 };
    static constexpr EffectParameter Spread { &S::mSpread, L"Spread", S::spreadDefault, 0.0, 180.0, 1 };
    static constexpr EffectParameter Mix { &S::mMix, L"Mix", S::mixDefault, 0.0, 100.0, 1 };
};

class ChorusEffect : public StereoRealtimeEffect<ChorusSettings, ChorusState, ChorusDsp>
{
    DAW_MODULATION_EFFECT_COMMON
    using S = ChorusSettings;
    static constexpr EffectParameter Voices { &S::mVoices, L"Voices", S::voicesDefault, 1.0, 4.0, 1 };
    static constexpr EffectParameter Delay { &S::mDelay, L"Delay", S::delayDefault, 5.0, 35.0, 1 };
    static constexpr EffectParameter Depth { &S::mDepth, L"Depth", S::depthDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Rate { &S::mRate, L"Rate", S::rateDefault, 0.05, 5.0, 1 };
    static constexpr EffectParameter Spread { &S::mSpread, L"Spread", S::spreadDefault, 0.0, 180.0, 1 };
    static constexpr EffectParameter Mix { &S::mMix, L"Mix", S::mixDefault, 0.0, 100.0, 1 };
};

#undef DAW_MODULATION_EFFECT_COMMON
}
