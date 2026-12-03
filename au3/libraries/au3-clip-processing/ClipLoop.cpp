/*
 * Audacity: A Digital Audio Editor
 */
#include "ClipLoop.h"

#include "au3-xml/XMLAttributeValueView.h"
#include "au3-xml/XMLWriter.h"

#include <algorithm>

static constexpr auto LoopDuration_attr = "dawLoopDuration";

static const ClipInterface::ClipAttachments::RegisteredFactory keyClipLoop{
    [](ClipInterface& clip) { return std::make_unique<ClipLoop>(clip); }
};

ClipLoop::ClipLoop(ClipInterface& clip)
{
    Reparent(clip);
}

ClipLoop& ClipLoop::Get(ClipInterface& clip)
{
    return clip.ClipAttachments::Get<ClipLoop>(keyClipLoop);
}

const ClipLoop& ClipLoop::Get(const ClipInterface& clip)
{
    return Get(const_cast<ClipInterface&>(clip));
}

std::unique_ptr<ClipInterfaceAttachment> ClipLoop::Clone() const
{
    auto clone = std::make_unique<ClipLoop>(*m_clip);
    clone->m_loopDuration = m_loopDuration;
    return clone;
}

void ClipLoop::Reparent(ClipInterface& clip)
{
    m_clip = &clip;
    // The loop is stretched along with the clip
    m_stretchChangedSubscription = clip.SubscribeToStretchRatioChange([this](double oldRatio, double newRatio) {
        if (oldRatio > 0) {
            m_loopDuration *= newRatio / oldRatio;
        }
    });
}

void ClipLoop::WriteXMLAttributes(XMLWriter& writer) const
{
    if (m_loopDuration > 0) {
        writer.WriteAttr(LoopDuration_attr, m_loopDuration, 8);
    }
}

bool ClipLoop::HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView)
{
    if (attr != LoopDuration_attr) {
        return false;
    }
    double value;
    if (!valueView.TryGet(value)) {
        return false;
    }
    m_loopDuration = std::max(0.0, value);
    return true;
}

void ClipLoop::OnSplit(ClipSide)
{
    m_loopDuration = 0.0;
}

void ClipLoop::setLoopDuration(double duration)
{
    m_loopDuration = std::max(0.0, duration);
}

double ClipLoop::loopDuration() const
{
    const double playDuration = m_clip->GetPlayEndTime() - m_clip->GetPlayStartTime();
    if (m_loopDuration > 0 && m_loopDuration <= playDuration + 1e-9) {
        return m_loopDuration;
    }
    return playDuration;
}
