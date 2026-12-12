/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: effect curves on audio clips
 */
#include "WaveClipEffectCurves.h"

#include "WaveClip.h"

#include "au3-clip-processing/EffectCurveSpline.h"
#include "au3-xml/XMLAttributeValueView.h"
#include "au3-xml/XMLWriter.h"

#include <sstream>
#include <string>

namespace {
constexpr auto EffectCurvesAttr = "dawEffectCurves";

const ClipInterface::ClipAttachments::RegisteredFactory keyEffectCurves{
    [](ClipInterface& clip) { return std::make_unique<WaveClipEffectCurves>(clip); }
};
}

WaveClipEffectCurves::WaveClipEffectCurves(ClipInterface& clip)
{
    Reparent(clip);
}

WaveClipEffectCurves& WaveClipEffectCurves::Get(ClipInterface& clip)
{
    return clip.ClipAttachments::Get<WaveClipEffectCurves>(keyEffectCurves);
}

const WaveClipEffectCurves& WaveClipEffectCurves::Get(const ClipInterface& clip)
{
    return Get(const_cast<ClipInterface&>(clip));
}

std::unique_ptr<ClipInterfaceAttachment> WaveClipEffectCurves::Clone() const
{
    // Still refers to our clip: the copy of the clip reparents it.
    auto clone = std::make_unique<WaveClipEffectCurves>(*m_clip);
    clone->curves = curves;
    return clone;
}

void WaveClipEffectCurves::Reparent(ClipInterface& clip)
{
    m_clip = &clip;
    // Stretching the clip stretches its curves along with the audio
    m_stretchChangedSubscription = clip.SubscribeToStretchRatioChange(
        [this](double oldRatio, double newRatio) {
        if (oldRatio <= 0.0) {
            return;
        }
        const double change = newRatio / oldRatio;
        for (auto& curve : curves) {
            curve.rangeStart *= change;
            curve.rangeEnd *= change;
        }
    });
}

double WaveClipEffectCurves::originTime() const
{
    if (const auto* waveClip = dynamic_cast<const WaveClip*>(m_clip)) {
        return waveClip->GetSequenceStartTime();
    }
    return m_clip ? m_clip->GetPlayStartTime() : 0.0;
}

std::string WaveClipEffectCurves::ToString(const std::vector<ClipEffectCurve>& curves)
{
    std::ostringstream out;
    out.precision(17);
    for (const auto& curve : curves) {
        out << curve.id << '/' << curve.rangeStart << '/' << curve.rangeEnd << '/' << effectcurve::toString(curve.points) << ';';
    }
    return out.str();
}

std::vector<ClipEffectCurve> WaveClipEffectCurves::FromString(std::string_view text)
{
    std::vector<ClipEffectCurve> result;
    std::istringstream in { std::string(text) };
    std::string item;
    while (std::getline(in, item, ';')) {
        std::vector<std::string> fields;
        std::istringstream f(item);
        std::string field;
        while (std::getline(f, field, '/')) {
            fields.push_back(field);
        }
        if (fields.size() < 4) {
            continue;
        }
        ClipEffectCurve curve;
        try {
            curve.id = std::stoull(fields[0]);
            curve.rangeStart = std::stod(fields[1]);
            curve.rangeEnd = std::stod(fields[2]);
        } catch (...) {
            continue;
        }
        curve.points = effectcurve::fromString(fields[3]);
        if (curve.id == 0 || !(curve.rangeEnd > curve.rangeStart) || curve.points.empty()) {
            continue;
        }
        result.push_back(std::move(curve));
    }
    return result;
}

void WaveClipEffectCurves::WriteXMLAttributes(XMLWriter& writer) const
{
    if (curves.empty()) {
        return;
    }
    writer.WriteAttr(EffectCurvesAttr, wxString::FromUTF8(ToString(curves)));
}

bool WaveClipEffectCurves::HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView)
{
    if (attr != EffectCurvesAttr) {
        return false;
    }
    curves = FromString(valueView.ToString());
    return true;
}
