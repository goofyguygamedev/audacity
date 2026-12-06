/*
 * Audacity: A Digital Audio Editor
 */
#include "gateviewmodel.h"

#include "framework/global/translation.h"

#include "gateeffect.h"

using namespace au::effects;

namespace {
using S = GateSettings;
using E = GateEffect;

QString tr(const char* s)
{
    return muse::qtrc("effects/gate", s);
}
}

GateViewModel::GateViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void GateViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<S>(modifier);
}

bool GateViewModel::readMonitor(float& level, float& value, unsigned& updates) const
{
    return readMonitorOf<E>(level, value, updates);
}

double GateViewModel::threshold() const
{
    return settings<S>().mThreshold;
}

double GateViewModel::closeThreshold() const
{
    return settings<S>().mThreshold - settings<S>().mHysteresis;
}

auto GateViewModel::makeParams() -> std::vector<Param>
{
    const S& s = settings<S>();
    const QString dB = muse::qtrc("global", "dB");
    auto p = [](const char* key, const QString& title, const QString& unit, double value, double min, double max,
                double step, double S::* member, double middle = 0.0) {
        return Param { key, title, unit, value, min, max, step,
                       [member](EffectSettings& es, double v) { es.cast<S>()->*member = v; }, middle };
    };
    return {
        p("Threshold", tr("Threshold"), dB, s.mThreshold, E::Threshold.min, E::Threshold.max, 0.1, &S::mThreshold),
        p("Floor", tr("Reduction"), dB, s.mFloor, E::Floor.min, E::Floor.max, 0.1, &S::mFloor),
        p("Attack", tr("Attack"), "ms", s.mAttack, E::Attack.min, E::Attack.max, 0.1, &S::mAttack, 5.0),
        p("Hold", tr("Hold"), "ms", s.mHold, E::Hold.min, E::Hold.max, 1, &S::mHold, 100.0),
        p("Release", tr("Release"), "ms", s.mRelease, E::Release.min, E::Release.max, 1, &S::mRelease, 200.0),
        p("Hysteresis", tr("Hysteresis"), dB, s.mHysteresis, E::Hysteresis.min, E::Hysteresis.max, 0.1, &S::mHysteresis),
    };
}
