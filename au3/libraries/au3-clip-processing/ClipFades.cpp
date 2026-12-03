/*
 * Audacity: A Digital Audio Editor
 */
#include "ClipFades.h"

#include "au3-xml/XMLAttributeValueView.h"
#include "au3-xml/XMLWriter.h"

#include <algorithm>
#include <cstdio>  // daw/main
#include <cstdlib> // daw/main
#include <string>  // daw/main
#include <cmath>
#include <numbers>
#include <optional>

static constexpr auto FadeIn_attr = "fadeIn";
static constexpr auto FadeOut_attr = "fadeOut";
static constexpr auto FadeInType_attr = "fadeInType";
static constexpr auto FadeOutType_attr = "fadeOutType";
// daw/main: control points of custom fades, as space-separated gains
static constexpr auto FadeInCurve_attr = "dawFadeInCurve";
static constexpr auto FadeOutCurve_attr = "dawFadeOutCurve";

namespace {
//! 10^(floorDb * (1 - t) / 20) = exp(floorDb * ln(10) / 20 * (1 - t)), `exp` being cheaper than `pow`
constexpr auto exponentialFadeExponent = ClipFades::fadeLogRangeDb * std::numbers::ln10 / 20.0;
const auto fadeFloor = std::pow(10, ClipFades::fadeLogRangeDb / 20);

std::optional<FadeType> fadeTypeFromValue(int value)
{
    for (const auto type : { FadeType::Linear, FadeType::Logarithmic, FadeType::Exponential,
                             FadeType::SquareRoot, FadeType::EqualPower, FadeType::SCurve,
                             FadeType::Custom /* daw/main */ }) {
        if (value == static_cast<int>(type)) {
            return type;
        }
    }
    return std::nullopt;
}

// daw/main
std::string splineToString(const FadeSpline& spline)
{
    std::string result;
    char buffer[32];
    for (int i = 0; i < spline.count; ++i) {
        std::snprintf(buffer, sizeof(buffer), i == 0 ? "%.6g" : " %.6g", static_cast<double>(spline.y[i]));
        result += buffer;
    }
    return result;
}

// daw/main
std::optional<FadeSpline> splineFromString(std::string_view text)
{
    FadeSpline spline;
    std::string str(text);
    const char* p = str.c_str();
    char* end = nullptr;
    while (true) {
        const double value = std::strtod(p, &end);
        if (end == p) {
            break;
        }
        if (spline.count == FadeSpline::maxPoints) {
            return std::nullopt;
        }
        spline.y[spline.count++] = static_cast<float>(std::clamp(value, 0.0, 1.0));
        p = end;
    }
    if (spline.count == 0) {
        return std::nullopt;
    }
    return spline;
}
}

// daw/main
FadeSpline ClipFades::AtomicSpline::load() const
{
    FadeSpline spline;
    spline.count = std::clamp(count.load(), 0, FadeSpline::maxPoints);
    for (int i = 0; i < spline.count; ++i) {
        spline.y[i] = y[i].load();
    }
    return spline;
}

// daw/main
void ClipFades::AtomicSpline::store(const FadeSpline& spline)
{
    const int n = std::clamp(spline.count, 0, FadeSpline::maxPoints);
    for (int i = 0; i < n; ++i) {
        y[i] = spline.y[i];
    }
    count = n;
}

static const ClipInterface::ClipAttachments::RegisteredFactory keyClipFades{
    [](ClipInterface& clip) { return std::make_unique<ClipFades>(clip); }
};

ClipFades::ClipFades(ClipInterface& clip)
{
    Reparent(clip);
}

ClipFades& ClipFades::Get(ClipInterface& clip)
{
    return clip.ClipAttachments::Get<ClipFades>(keyClipFades);
}

const ClipFades& ClipFades::Get(const ClipInterface& clip)
{
    return Get(const_cast<ClipInterface&>(clip));
}

std::unique_ptr<ClipInterfaceAttachment> ClipFades::Clone() const
{
    // Still refers to our clip: the copy of the clip reparents it.
    auto clone = std::make_unique<ClipFades>(*m_clip);
    clone->m_fadeIn = m_fadeIn.load();
    clone->m_fadeOut = m_fadeOut.load();
    clone->m_draggingSide = m_draggingSide.load();
    clone->m_fadeInType = m_fadeInType.load();
    clone->m_fadeOutType = m_fadeOutType.load();
    clone->m_fadeInSpline.store(m_fadeInSpline.load()); // daw/main
    clone->m_fadeOutSpline.store(m_fadeOutSpline.load()); // daw/main
    return clone;
}

void ClipFades::Reparent(ClipInterface& clip)
{
    m_clip = &clip;
    mStretchChangedSubscription = clip.SubscribeToStretchRatioChange(
        [this](double oldRatio, double newRatio) {
        const auto ratioChange = newRatio / oldRatio;
        m_fadeIn = m_fadeIn * ratioChange;
        m_fadeOut = m_fadeOut * ratioChange;
        Publish(ClipFadesChange {});
    });
}

double ClipFades::playDuration() const
{
    return m_clip->GetPlayEndTime() - m_clip->GetPlayStartTime();
}

void ClipFades::WriteXMLAttributes(XMLWriter& writer) const
{
    // Don't write the raw values, or we'd also have to write the `m_draggingSide` state.
    writer.WriteAttr(FadeIn_attr, fadeIn(), 8);
    writer.WriteAttr(FadeOut_attr, fadeOut(), 8);
    writer.WriteAttr(FadeInType_attr, static_cast<int>(fadeInType()));
    writer.WriteAttr(FadeOutType_attr, static_cast<int>(fadeOutType()));
    // daw/main
    if (const auto in = fadeInSpline(); in.isValid()) {
        writer.WriteAttr(FadeInCurve_attr, wxString(splineToString(in)));
    }
    if (const auto out = fadeOutSpline(); out.isValid()) {
        writer.WriteAttr(FadeOutCurve_attr, wxString(splineToString(out)));
    }
}

bool ClipFades::HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView)
{
    double value;
    if (attr == FadeIn_attr) {
        if (!valueView.TryGet(value)) {
            return false;
        }
        m_fadeIn = value;
        Publish(ClipFadesChange {});
        return true;
    }
    if (attr == FadeOut_attr) {
        if (!valueView.TryGet(value)) {
            return false;
        }
        m_fadeOut = value;
        Publish(ClipFadesChange {});
        return true;
    }
    if (attr == FadeInType_attr || attr == FadeOutType_attr) {
        int typeValue;
        if (!valueView.TryGet(typeValue)) {
            return false;
        }
        const auto type = fadeTypeFromValue(typeValue);
        if (!type) {
            return false;
        }
        (attr == FadeInType_attr ? m_fadeInType : m_fadeOutType) = *type;
        Publish(ClipFadesChange {});
        return true;
    }
    // daw/main
    if (attr == FadeInCurve_attr || attr == FadeOutCurve_attr) {
        const auto spline = splineFromString(valueView.ToString());
        if (!spline) {
            return false;
        }
        (attr == FadeInCurve_attr ? m_fadeInSpline : m_fadeOutSpline).store(*spline);
        Publish(ClipFadesChange {});
        return true;
    }
    return false;
}

void ClipFades::OnSplit(ClipSide splitSide)
{
    (splitSide == ClipSide::Left ? m_fadeIn : m_fadeOut) = 0.0;
    Publish(ClipFadesChange {});
}

double ClipFades::fadeIn() const
{
    if (m_draggingSide == ClipSide::Left) {
        return std::clamp(m_fadeIn.load(), 0., playDuration());
    } else {
        // Leave room for the effective fade-out, not the raw one, which may exceed the clip, e.g. after trimming.
        return std::clamp(m_fadeIn.load(), 0., playDuration() - fadeOut());
    }
}

void ClipFades::setFadeIn(double value)
{
    m_fadeIn = std::clamp(value, 0., playDuration());
    m_draggingSide = ClipSide::Left;
    Publish(ClipFadesChange {});
}

double ClipFades::fadeOut() const
{
    if (m_draggingSide == ClipSide::Right) {
        return std::clamp(m_fadeOut.load(), 0., playDuration());
    } else {
        // Leave room for the effective fade-in, not the raw one, which may exceed the clip, e.g. after trimming.
        return std::clamp(m_fadeOut.load(), 0., playDuration() - fadeIn());
    }
}

void ClipFades::setFadeOut(double value)
{
    m_fadeOut = std::clamp(value, 0., playDuration());
    m_draggingSide = ClipSide::Right;
    Publish(ClipFadesChange {});
}

void ClipFades::setDraggingSide(ClipSide side)
{
    if (side == m_draggingSide) {
        return;
    }
    m_fadeIn = fadeIn();
    m_fadeOut = fadeOut();
    m_draggingSide = side;
    Publish(ClipFadesChange {});
}

double ClipFades::fadeGain(FadeType type, double t)
{
    // Positions may be marginally outside of the fade
    t = std::clamp(t, 0.0, 1.0);
    switch (type) {
    case FadeType::Exponential:
        // Linear in dB from `fadeLogRangeDb` to 0dB, offset and scaled to go from 0 to 1.
        return (std::exp(exponentialFadeExponent * (1.0 - t)) - fadeFloor) / (1.0 - fadeFloor);
    case FadeType::Logarithmic:
    {
        // The inverse function of the exponential fade.
        const auto u = fadeFloor + t * (1.0 - fadeFloor);
        // Rounding may take the gain marginally below 0 at `t == 0`
        return std::max(0.0, 1.0 - 20.0 * std::log10(u) / ClipFades::fadeLogRangeDb);
    }
    case FadeType::SquareRoot:
        return std::sqrt(t);
    case FadeType::EqualPower:
        // Quarter of a sine period
        return std::sin(std::numbers::pi / 2.0 * t);
    case FadeType::SCurve:
        // Half of a raised cosine period
        return 0.5 * (1.0 - std::cos(std::numbers::pi * t));
    case FadeType::Linear:
    default:
        return t;
    }
}

// daw/main
double ClipFades::fadeGain(FadeType type, double t, const FadeSpline& spline)
{
    if (type == FadeType::Custom) {
        return spline.evaluate(t);
    }
    return fadeGain(type, t);
}

double ClipFades::Snapshot::gainAt(double t) const
{
    auto gain = 1.0;
    if (fadeIn > 0 && t < fadeIn) {
        gain *= fadeGain(fadeInType, t / fadeIn, fadeInSpline); // daw/main: spline
    }
    if (fadeOut > 0 && t > playDuration - fadeOut) {
        gain *= fadeGain(fadeOutType, (playDuration - t) / fadeOut, fadeOutSpline); // daw/main: spline
    }
    return gain;
}

ClipFades::Snapshot ClipFades::snapshot() const
{
    return { playDuration(), fadeIn(), fadeOut(), fadeInType(), fadeOutType(),
             fadeInSpline(), fadeOutSpline() }; // daw/main: splines
}

double ClipFades::gainAt(double timeFromPlayStart) const
{
    return snapshot().gainAt(timeFromPlayStart);
}

Observer::Subscription ClipFades::SubscribeToChanges(std::function<void()> cb) const
{
    // Consider the list of subscribers as a mutable member that doesn't change real state
    return const_cast<ClipFades*>(this)->Subscribe([cb](const ClipFadesChange&) { cb(); });
}

FadeType ClipFades::fadeInType() const
{
    return m_fadeInType;
}

void ClipFades::setFadeInType(FadeType type)
{
    if (type == m_fadeInType) {
        return;
    }
    m_fadeInType = type;
    Publish(ClipFadesChange {});
}

FadeType ClipFades::fadeOutType() const
{
    return m_fadeOutType;
}

void ClipFades::setFadeOutType(FadeType type)
{
    if (type == m_fadeOutType) {
        return;
    }
    m_fadeOutType = type;
    Publish(ClipFadesChange {});
}

// daw/main
FadeSpline ClipFades::fadeInSpline() const
{
    return m_fadeInSpline.load();
}

// daw/main
void ClipFades::setFadeInSpline(const FadeSpline& spline)
{
    if (spline == fadeInSpline()) {
        return;
    }
    m_fadeInSpline.store(spline);
    Publish(ClipFadesChange {});
}

// daw/main
FadeSpline ClipFades::fadeOutSpline() const
{
    return m_fadeOutSpline.load();
}

// daw/main
void ClipFades::setFadeOutSpline(const FadeSpline& spline)
{
    if (spline == fadeOutSpline()) {
        return;
    }
    m_fadeOutSpline.store(spline);
    Publish(ClipFadesChange {});
}
