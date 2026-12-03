/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

// daw/main: the loop-extend handle of audio clips, see `.ai/DECISIONS.md`

#include "ClipInterface.h"

//! How long one loop of a clip is, in seconds of play time, once its audio has been repeated by the loop handle.
//! 0 when the clip was never extended: then its whole play length is one loop.
//! As a clip attachment, it is copied along with the clip (paste, undo history) and saved in the project file.
class ClipLoop final : public ClipInterfaceAttachment
{
public:
    explicit ClipLoop(ClipInterface& clip);

    static ClipLoop& Get(ClipInterface& clip);
    static const ClipLoop& Get(const ClipInterface& clip);

    std::unique_ptr<ClipInterfaceAttachment> Clone() const override;
    void Reparent(ClipInterface& clip) override;

    void WriteXMLAttributes(XMLWriter& writer) const override;
    bool HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView) override;

    //! Each half of a split clip is a clip of its own
    void OnSplit(ClipSide splitSide) override;

    //! The stored loop length, or 0
    double rawLoopDuration() const { return m_loopDuration; }
    void setLoopDuration(double duration);

    //! The length of one loop: the stored one, if valid, else the whole clip
    double loopDuration() const;

private:
    ClipInterface* m_clip = nullptr;
    double m_loopDuration = 0.0;
    Observer::Subscription m_stretchChangedSubscription;
};
