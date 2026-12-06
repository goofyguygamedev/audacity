/*
 * Audacity: A Digital Audio Editor
 */
#include "distortionviewmodel.h"

#include <algorithm>
#include <cmath>

#include "framework/global/translation.h"

#include "distortioneffect.h"

using namespace au::effects;

namespace {
using S = EffectDistortionSettings;
using E = DistortionEffect;

QString tr(const char* s)
{
    return muse::qtrc("effects/distortion", s);
}
}

DistortionViewModel::DistortionViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void DistortionViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<S>(modifier);
}

auto DistortionViewModel::makeChoice() -> Choice
{
    Choice c;
    c.title = tr("Distortion type");
    // Same order as DistortionBase::kTableType.
    c.options = {
        tr("Hard clipping"), tr("Soft clipping"), tr("Soft overdrive"), tr("Medium overdrive"),
        tr("Hard overdrive"), tr("Cubic curve (odd harmonics)"), tr("Even harmonics"),
        tr("Expand and compress"), tr("Leveller"), tr("Rectifier distortion"), tr("Hard limiter 1413"),
    };
    c.current = settings<S>().mTableChoiceIndx;
    c.setter = [](EffectSettings& es, int i) {
        es.cast<S>()->mTableChoiceIndx = std::clamp(i, 0, int(E::nTableTypes) - 1);
    };
    return c;
}

auto DistortionViewModel::makeToggle() -> Toggle
{
    Toggle t;
    t.title = tr("DC blocking filter");
    t.on = settings<S>().mDCBlock;
    t.setter = [](EffectSettings& es, bool on) { es.cast<S>()->mDCBlock = on; };
    return t;
}

auto DistortionViewModel::makeParams() -> std::vector<Param>
{
    const S& s = settings<S>();
    const QString dB = muse::qtrc("global", "dB");
    const QString pct = "%";

    auto threshold = [&](const QString& title) {
        return Param { "threshold", title, dB, s.mThreshold_dB, E::Threshold_dB.min, E::Threshold_dB.max, 0.1,
                       [](EffectSettings& es, double v) { es.cast<S>()->mThreshold_dB = v; } };
    };
    auto noiseFloor = [&](const QString& title) {
        return Param { "noiseFloor", title, dB, s.mNoiseFloor, E::NoiseFloor.min, E::NoiseFloor.max, 1,
                       [](EffectSettings& es, double v) { es.cast<S>()->mNoiseFloor = v; } };
    };
    auto param1 = [&](const QString& title) {
        return Param { "param1", title, pct, s.mParam1, E::Param1.min, E::Param1.max, 1,
                       [](EffectSettings& es, double v) { es.cast<S>()->mParam1 = v; } };
    };
    auto param2 = [&](const QString& title) {
        return Param { "param2", title, pct, s.mParam2, E::Param2.min, E::Param2.max, 1,
                       [](EffectSettings& es, double v) { es.cast<S>()->mParam2 = v; } };
    };
    auto repeats = [&](const QString& title) {
        return Param { "repeats", title, QString(), double(s.mRepeats), double(E::Repeats.min), double(E::Repeats.max), 1,
                       [](EffectSettings& es, double v) { es.cast<S>()->mRepeats = int(std::lround(v)); } };
    };

    // Labels follow Audacity 3's Distortion dialog; controls a type ignores are left out.
    switch (s.mTableChoiceIndx) {
    case E::kHardClip:
        return { threshold(tr("Clipping level")), param1(tr("Drive")), param2(tr("Make-up gain")) };
    case E::kSoftClip:
        return { threshold(tr("Clipping threshold")), param1(tr("Hardness")), param2(tr("Make-up gain")) };
    case E::kHalfSinCurve:
    case E::kExpCurve:
    case E::kLogCurve:
    case E::kSinCurve:
        return { param1(tr("Distortion amount")), param2(tr("Output level")) };
    case E::kCubic:
        return { param1(tr("Distortion amount")), param2(tr("Output level")), repeats(tr("Repeat processing")) };
    case E::kEvenHarmonics:
        return { param1(tr("Distortion amount")), param2(tr("Harmonic brightness")) };
    case E::kLeveller:
        return { noiseFloor(tr("Noise floor")), param1(tr("Levelling fine adjustment")), repeats(tr("Degree of levelling")) };
    case E::kRectifier:
        return { param1(tr("Distortion amount")) };
    case E::kHardLimiter:
        return { threshold(tr("dB limit")), param1(tr("Wet level")), param2(tr("Residual level")) };
    default:
        return { param1(tr("Parameter 1")), param2(tr("Parameter 2")) };
    }
}
