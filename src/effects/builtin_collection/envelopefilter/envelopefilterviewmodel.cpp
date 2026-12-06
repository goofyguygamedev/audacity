/*
 * Audacity: A Digital Audio Editor
 */
#include "envelopefilterviewmodel.h"

#include <algorithm>

#include "framework/global/translation.h"

#include "envelopefiltereffect.h"

using namespace au::effects;

namespace {
using S = EnvelopeFilterSettings;
using E = EnvelopeFilterEffect;
constexpr double kGraphRate = 48000.0;

QString tr(const char* s)
{
    return muse::qtrc("effects/envelopefilter", s);
}
}

EnvelopeFilterViewModel::EnvelopeFilterViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void EnvelopeFilterViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<S>(modifier);
}

bool EnvelopeFilterViewModel::readMonitor(float& level, float& value, unsigned& updates) const
{
    return readMonitorOf<E>(level, value, updates);
}

int EnvelopeFilterViewModel::mode() const
{
    return settings<S>().mMode;
}

double EnvelopeFilterViewModel::restFreq() const
{
    return EnvelopeFilterDsp::cutoffFor(settings<S>(), 0.0, kGraphRate);
}

double EnvelopeFilterViewModel::peakFreq() const
{
    return EnvelopeFilterDsp::cutoffFor(settings<S>(), 1.0, kGraphRate);
}

double EnvelopeFilterViewModel::resonance() const
{
    return settings<S>().mResonance;
}

auto EnvelopeFilterViewModel::makeChoice() -> Choice
{
    Choice c;
    c.title = tr("Filter type");
    c.options = { tr("Low-pass"), tr("Band-pass (wah)"), tr("High-pass") };
    c.current = settings<S>().mMode;
    c.setter = [](EffectSettings& es, int i) { es.cast<S>()->mMode = std::clamp(i, 0, int(S::NumModes) - 1); };
    return c;
}

auto EnvelopeFilterViewModel::makeToggle() -> Toggle
{
    Toggle t;
    t.title = tr("Sweep down (louder = darker)");
    t.on = settings<S>().mDown;
    t.setter = [](EffectSettings& es, bool on) { es.cast<S>()->mDown = on; };
    return t;
}

auto EnvelopeFilterViewModel::makeParams() -> std::vector<Param>
{
    const S& s = settings<S>();
    auto p = [](const char* key, const QString& title, const QString& unit, double value, double min, double max,
                double step, double S::* member, double middle = 0.0) {
        return Param { key, title, unit, value, min, max, step,
                       [member](EffectSettings& es, double v) { es.cast<S>()->*member = v; }, middle };
    };
    return {
        p("Sensitivity", tr("Sensitivity"), "%", s.mSensitivity, E::Sensitivity.min, E::Sensitivity.max, 1, &S::mSensitivity),
        p("Frequency", tr("Frequency"), "Hz", s.mBaseFreq, E::BaseFreq.min, E::BaseFreq.max, 1, &S::mBaseFreq, 400.0),
        p("Range", tr("Range"), tr("oct"), s.mRange, E::Range.min, E::Range.max, 0.1, &S::mRange),
        p("Resonance", tr("Resonance"), "Q", s.mResonance, E::Resonance.min, E::Resonance.max, 0.1, &S::mResonance, 4.0),
        p("Attack", tr("Attack"), "ms", s.mAttack, E::Attack.min, E::Attack.max, 1, &S::mAttack, 20.0),
        p("Release", tr("Release"), "ms", s.mRelease, E::Release.min, E::Release.max, 1, &S::mRelease, 250.0),
        p("Mix", tr("Mix"), "%", s.mMix, E::Mix.min, E::Mix.max, 1, &S::mMix),
    };
}
