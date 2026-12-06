/*
 * Audacity: A Digital Audio Editor
 */
#include "orbitviewmodel.h"

#include <algorithm>

#include "framework/global/translation.h"

#include "orbiteffect.h"

using namespace au::effects;

namespace {
using S = OrbitSettings;
using E = OrbitEffect;

QString tr(const char* s)
{
    return muse::qtrc("effects/orbit", s);
}
}

OrbitViewModel::OrbitViewModel(QObject* parent, int instanceId)
    : KnobEffectViewModel(parent, instanceId)
{
}

void OrbitViewModel::applyModifier(const std::function<void(EffectSettings&)>& modifier)
{
    modifySettings<S>(modifier);
}

bool OrbitViewModel::readMonitor(float& level, float& value, unsigned& updates) const
{
    return readMonitorOf<E>(level, value, updates);
}

int OrbitViewModel::motion() const
{
    return settings<S>().mMotion;
}

double OrbitViewModel::rate() const
{
    return settings<S>().mRate;
}

double OrbitViewModel::depth() const
{
    return settings<S>().mDepth / 100.0;
}

double OrbitViewModel::start() const
{
    return settings<S>().mStart / 360.0;
}

QVariantList OrbitViewModel::positionAt(double phase) const
{
    const OrbitPosition p = OrbitProcessor::position(motion(), phase + start(), depth());
    return { p.x, p.y, p.z };
}

auto OrbitViewModel::makeChoice() -> Choice
{
    Choice c;
    c.title = tr("Motion");
    // Same order as OrbitSettings::Motion.
    c.options = { tr("Full circle (clockwise)"), tr("Full circle (counter-clockwise)"), tr("Ping-pong (left and right)"),
                  tr("Front and back"), tr("Up and down"), tr("Over the head (ear to ear)"), tr("Figure eight") };
    c.current = settings<S>().mMotion;
    c.setter = [](EffectSettings& es, int i) { es.cast<S>()->mMotion = std::clamp(i, 0, int(S::NumMotions) - 1); };
    return c;
}

auto OrbitViewModel::makeParams() -> std::vector<Param>
{
    const S& s = settings<S>();
    auto p = [](const char* key, const QString& title, const QString& unit, double value, double min, double max,
                double step, double S::* member, double middle = 0.0) {
        return Param { key, title, unit, value, min, max, step,
                       [member](EffectSettings& es, double v) { es.cast<S>()->*member = v; }, middle };
    };
    return {
        p("Rate", tr("Rate"), "Hz", s.mRate, E::Rate.min, E::Rate.max, 0.01, &S::mRate, 0.5),
        p("Depth", tr("Depth"), "%", s.mDepth, E::Depth.min, E::Depth.max, 1, &S::mDepth),
        p("Realism", tr("3D realism"), "%", s.mRealism, E::Realism.min, E::Realism.max, 1, &S::mRealism),
        p("Start", tr("Start position"), "°", s.mStart, E::Start.min, E::Start.max, 1, &S::mStart),
        p("Mix", tr("Mix"), "%", s.mMix, E::Mix.min, E::Mix.max, 1, &S::mMix),
    };
}
