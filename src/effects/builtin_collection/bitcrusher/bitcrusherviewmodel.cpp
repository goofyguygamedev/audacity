/*
 * Audacity: A Digital Audio Editor
 */
#include "bitcrusherviewmodel.h"

#include "framework/global/translation.h"

#include "bitcrushereffect.h"

using namespace au::effects;

BitcrusherViewModel::BitcrusherViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void BitcrusherViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<BitcrusherSettings>(modifier);
}

auto BitcrusherViewModel::makeParams() -> std::vector<Param>
{
    const BitcrusherSettings& s = settings<BitcrusherSettings>();
    return {
        Param { "Bits", muse::qtrc("effects/bitcrusher", "Bit depth"), QString(""), s.mBits,
                BitcrusherEffect::Bits.min, BitcrusherEffect::Bits.max, 0.1,
                [](EffectSettings& es, double v) { es.cast<BitcrusherSettings>()->mBits = v; } },
        Param { "SampleRate", muse::qtrc("effects/bitcrusher", "Sample rate"), QString("Hz"), s.mRate,
                BitcrusherEffect::Rate.min, BitcrusherEffect::Rate.max, 10,
                [](EffectSettings& es, double v) { es.cast<BitcrusherSettings>()->mRate = v; }, 8000.0 },
        Param { "Mix", muse::qtrc("effects/bitcrusher", "Mix"), QString("%"), s.mMix,
                BitcrusherEffect::Mix.min, BitcrusherEffect::Mix.max, 1,
                [](EffectSettings& es, double v) { es.cast<BitcrusherSettings>()->mMix = v; } },
        Param { "Output", muse::qtrc("effects/bitcrusher", "Output"), muse::qtrc("global", "dB"), s.mOutput,
                BitcrusherEffect::Output.min, BitcrusherEffect::Output.max, 0.1,
                [](EffectSettings& es, double v) { es.cast<BitcrusherSettings>()->mOutput = v; } },
    };
}
