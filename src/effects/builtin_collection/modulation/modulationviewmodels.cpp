/*
 * Audacity: A Digital Audio Editor
 */
#include "modulationviewmodels.h"

#include <algorithm>

#include "framework/global/translation.h"

#include "modulationeffects.h"

using namespace au::effects;

namespace {
QStringList shapeNames()
{
    return { muse::qtrc("effects/modulation", "Sine"), muse::qtrc("effects/modulation", "Triangle"),
             muse::qtrc("effects/modulation", "Square") };
}
}

// ---- Tremolo

TremoloViewModel::TremoloViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void TremoloViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<TremoloSettings>(modifier);
}

auto TremoloViewModel::makeParams() -> std::vector<Param>
{
    const TremoloSettings& s = settings<TremoloSettings>();
    return {
        Param { "Rate", muse::qtrc("effects/tremolo", "Rate"), QString("Hz"), s.mRate,
                TremoloEffect::Rate.min, TremoloEffect::Rate.max, 0.1,
                [](EffectSettings& es, double v) { es.cast<TremoloSettings>()->mRate = v; }, 3.0 },
        Param { "Depth", muse::qtrc("effects/tremolo", "Depth"), QString("%"), s.mDepth,
                TremoloEffect::Depth.min, TremoloEffect::Depth.max, 1,
                [](EffectSettings& es, double v) { es.cast<TremoloSettings>()->mDepth = v; }, 0 },
        Param { "Spread", muse::qtrc("effects/tremolo", "Stereo spread"), QString::fromUtf8("\u00B0"), s.mSpread,
                TremoloEffect::Spread.min, TremoloEffect::Spread.max, 1,
                [](EffectSettings& es, double v) { es.cast<TremoloSettings>()->mSpread = v; }, 0 },
    };
}

auto TremoloViewModel::makeChoice() -> Choice
{
    Choice c;
    c.title = muse::qtrc("effects/modulation", "Shape");
    c.options = shapeNames();
    c.current = settings<TremoloSettings>().mShape;
    c.setter = [](EffectSettings& es, int i) { es.cast<TremoloSettings>()->mShape = std::clamp(i, 0, int(modulation::NumShapes) - 1); };
    return c;
}

// ---- AutoPan

AutoPanViewModel::AutoPanViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void AutoPanViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<AutoPanSettings>(modifier);
}

auto AutoPanViewModel::makeParams() -> std::vector<Param>
{
    const AutoPanSettings& s = settings<AutoPanSettings>();
    return {
        Param { "Rate", muse::qtrc("effects/autopan", "Rate"), QString("Hz"), s.mRate,
                AutoPanEffect::Rate.min, AutoPanEffect::Rate.max, 0.01,
                [](EffectSettings& es, double v) { es.cast<AutoPanSettings>()->mRate = v; }, 1.0 },
        Param { "Depth", muse::qtrc("effects/autopan", "Width"), QString("%"), s.mDepth,
                AutoPanEffect::Depth.min, AutoPanEffect::Depth.max, 1,
                [](EffectSettings& es, double v) { es.cast<AutoPanSettings>()->mDepth = v; }, 0 },
    };
}

auto AutoPanViewModel::makeChoice() -> Choice
{
    Choice c;
    c.title = muse::qtrc("effects/modulation", "Shape");
    c.options = shapeNames();
    c.current = settings<AutoPanSettings>().mShape;
    c.setter = [](EffectSettings& es, int i) { es.cast<AutoPanSettings>()->mShape = std::clamp(i, 0, int(modulation::NumShapes) - 1); };
    return c;
}

// ---- Vibrato

VibratoViewModel::VibratoViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void VibratoViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<VibratoSettings>(modifier);
}

auto VibratoViewModel::makeParams() -> std::vector<Param>
{
    const VibratoSettings& s = settings<VibratoSettings>();
    return {
        Param { "Rate", muse::qtrc("effects/vibrato", "Rate"), QString("Hz"), s.mRate,
                VibratoEffect::Rate.min, VibratoEffect::Rate.max, 0.1,
                [](EffectSettings& es, double v) { es.cast<VibratoSettings>()->mRate = v; }, 4.0 },
        Param { "Depth", muse::qtrc("effects/vibrato", "Depth"), muse::qtrc("effects/vibrato", "cents"), s.mDepth,
                VibratoEffect::Depth.min, VibratoEffect::Depth.max, 1,
                [](EffectSettings& es, double v) { es.cast<VibratoSettings>()->mDepth = v; }, 0 },
        Param { "Spread", muse::qtrc("effects/vibrato", "Stereo spread"), QString::fromUtf8("\u00B0"), s.mSpread,
                VibratoEffect::Spread.min, VibratoEffect::Spread.max, 1,
                [](EffectSettings& es, double v) { es.cast<VibratoSettings>()->mSpread = v; }, 0 },
        Param { "Mix", muse::qtrc("effects/vibrato", "Mix"), QString("%"), s.mMix,
                VibratoEffect::Mix.min, VibratoEffect::Mix.max, 1,
                [](EffectSettings& es, double v) { es.cast<VibratoSettings>()->mMix = v; }, 0 },
    };
}

// ---- Flanger

FlangerViewModel::FlangerViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void FlangerViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<FlangerSettings>(modifier);
}

auto FlangerViewModel::makeParams() -> std::vector<Param>
{
    const FlangerSettings& s = settings<FlangerSettings>();
    return {
        Param { "Delay", muse::qtrc("effects/flanger", "Delay"), QString("ms"), s.mDelay,
                FlangerEffect::Delay.min, FlangerEffect::Delay.max, 0.1,
                [](EffectSettings& es, double v) { es.cast<FlangerSettings>()->mDelay = v; }, 2.5 },
        Param { "Depth", muse::qtrc("effects/flanger", "Depth"), QString("%"), s.mDepth,
                FlangerEffect::Depth.min, FlangerEffect::Depth.max, 1,
                [](EffectSettings& es, double v) { es.cast<FlangerSettings>()->mDepth = v; }, 0 },
        Param { "Rate", muse::qtrc("effects/flanger", "Rate"), QString("Hz"), s.mRate,
                FlangerEffect::Rate.min, FlangerEffect::Rate.max, 0.01,
                [](EffectSettings& es, double v) { es.cast<FlangerSettings>()->mRate = v; }, 0.5 },
        Param { "Feedback", muse::qtrc("effects/flanger", "Feedback"), QString("%"), s.mFeedback,
                FlangerEffect::Feedback.min, FlangerEffect::Feedback.max, 1,
                [](EffectSettings& es, double v) { es.cast<FlangerSettings>()->mFeedback = v; }, 0 },
        Param { "Spread", muse::qtrc("effects/flanger", "Stereo spread"), QString::fromUtf8("\u00B0"), s.mSpread,
                FlangerEffect::Spread.min, FlangerEffect::Spread.max, 1,
                [](EffectSettings& es, double v) { es.cast<FlangerSettings>()->mSpread = v; }, 0 },
        Param { "Mix", muse::qtrc("effects/flanger", "Mix"), QString("%"), s.mMix,
                FlangerEffect::Mix.min, FlangerEffect::Mix.max, 1,
                [](EffectSettings& es, double v) { es.cast<FlangerSettings>()->mMix = v; }, 0 },
    };
}

// ---- Chorus

ChorusViewModel::ChorusViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void ChorusViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<ChorusSettings>(modifier);
}

auto ChorusViewModel::makeParams() -> std::vector<Param>
{
    const ChorusSettings& s = settings<ChorusSettings>();
    return {
        Param { "Voices", muse::qtrc("effects/chorus", "Voices"), QString(), s.mVoices,
                ChorusEffect::Voices.min, ChorusEffect::Voices.max, 1,
                [](EffectSettings& es, double v) { es.cast<ChorusSettings>()->mVoices = v; }, 0 },
        Param { "Delay", muse::qtrc("effects/chorus", "Delay"), QString("ms"), s.mDelay,
                ChorusEffect::Delay.min, ChorusEffect::Delay.max, 0.1,
                [](EffectSettings& es, double v) { es.cast<ChorusSettings>()->mDelay = v; }, 0 },
        Param { "Depth", muse::qtrc("effects/chorus", "Depth"), QString("%"), s.mDepth,
                ChorusEffect::Depth.min, ChorusEffect::Depth.max, 1,
                [](EffectSettings& es, double v) { es.cast<ChorusSettings>()->mDepth = v; }, 0 },
        Param { "Rate", muse::qtrc("effects/chorus", "Rate"), QString("Hz"), s.mRate,
                ChorusEffect::Rate.min, ChorusEffect::Rate.max, 0.01,
                [](EffectSettings& es, double v) { es.cast<ChorusSettings>()->mRate = v; }, 1.0 },
        Param { "Spread", muse::qtrc("effects/chorus", "Stereo spread"), QString::fromUtf8("\u00B0"), s.mSpread,
                ChorusEffect::Spread.min, ChorusEffect::Spread.max, 1,
                [](EffectSettings& es, double v) { es.cast<ChorusSettings>()->mSpread = v; }, 0 },
        Param { "Mix", muse::qtrc("effects/chorus", "Mix"), QString("%"), s.mMix,
                ChorusEffect::Mix.min, ChorusEffect::Mix.max, 1,
                [](EffectSettings& es, double v) { es.cast<ChorusSettings>()->mMix = v; }, 0 },
    };
}
