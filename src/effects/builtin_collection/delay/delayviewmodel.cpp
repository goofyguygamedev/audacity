/*
 * Audacity: A Digital Audio Editor
 */
#include "delayviewmodel.h"

#include "framework/global/translation.h"

#include "delayeffect.h"

using namespace au::effects;

DelayViewModel::DelayViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void DelayViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<DelaySettings>(modifier);
}

auto DelayViewModel::makeParams() -> std::vector<Param>
{
    const DelaySettings& s = settings<DelaySettings>();
    return {
        Param { "Time", muse::qtrc("effects/delay", "Time"), QString("ms"), s.mTime,
                DelayEffect::Time.min, DelayEffect::Time.max, 1,
                [](EffectSettings& es, double v) { es.cast<DelaySettings>()->mTime = v; }, 400.0 },
        Param { "Feedback", muse::qtrc("effects/delay", "Feedback"), QString("%"), s.mFeedback,
                DelayEffect::Feedback.min, DelayEffect::Feedback.max, 1,
                [](EffectSettings& es, double v) { es.cast<DelaySettings>()->mFeedback = v; } },
        Param { "Tone", muse::qtrc("effects/delay", "High cut"), QString("Hz"), s.mTone,
                DelayEffect::Tone.min, DelayEffect::Tone.max, 10,
                [](EffectSettings& es, double v) { es.cast<DelaySettings>()->mTone = v; }, 3000.0 },
        Param { "Mix", muse::qtrc("effects/delay", "Mix"), QString("%"), s.mMix,
                DelayEffect::Mix.min, DelayEffect::Mix.max, 1,
                [](EffectSettings& es, double v) { es.cast<DelaySettings>()->mMix = v; } },
    };
}
