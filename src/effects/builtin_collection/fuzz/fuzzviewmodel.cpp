/*
 * Audacity: A Digital Audio Editor
 */
#include "fuzzviewmodel.h"

#include "framework/global/translation.h"

#include "fuzzeffect.h"

using namespace au::effects;

FuzzViewModel::FuzzViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void FuzzViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<FuzzSettings>(modifier);
}

auto FuzzViewModel::makeParams() -> std::vector<Param>
{
    const FuzzSettings& s = settings<FuzzSettings>();
    return {
        Param { "Fuzz", muse::qtrc("effects/fuzz", "Fuzz"), QString("%"), s.mFuzz,
                FuzzEffect::Fuzz.min, FuzzEffect::Fuzz.max, 1,
                [](EffectSettings& es, double v) { es.cast<FuzzSettings>()->mFuzz = v; } },
        Param { "Tone", muse::qtrc("effects/fuzz", "Tone"), QString("%"), s.mTone,
                FuzzEffect::Tone.min, FuzzEffect::Tone.max, 1,
                [](EffectSettings& es, double v) { es.cast<FuzzSettings>()->mTone = v; } },
        Param { "Level", muse::qtrc("effects/fuzz", "Level"), muse::qtrc("global", "dB"), s.mLevel,
                FuzzEffect::Level.min, FuzzEffect::Level.max, 0.1,
                [](EffectSettings& es, double v) { es.cast<FuzzSettings>()->mLevel = v; } },
        Param { "Mix", muse::qtrc("effects/fuzz", "Mix"), QString("%"), s.mMix,
                FuzzEffect::Mix.min, FuzzEffect::Mix.max, 1,
                [](EffectSettings& es, double v) { es.cast<FuzzSettings>()->mMix = v; } },
    };
}
