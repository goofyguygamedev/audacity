/*
* Audacity: A Digital Audio Editor
*
* daw/main: a track's input source and record arm, saved with the project.
*/
#pragma once

#include "au3wrap/au3types.h"
#include "au3-track/Track.h"

#include "../../trackinputtypes.h"

namespace au::record {
class Au3TrackInputAttachment : public TrackAttachment
{
public:
    static Au3TrackInputAttachment& Get(au3::Au3Track& track);
    static const Au3TrackInputAttachment& Get(const au3::Au3Track& track);

    explicit Au3TrackInputAttachment(au3::Au3Track& track);

    void Reparent(const std::shared_ptr<au3::Au3Track>& parent) override;
    void CopyTo(au3::Au3Track& track) const override;
    void WriteXMLAttributes(XMLWriter& writer) const override;
    bool HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView) override;

    TrackInput input;
    bool armed = false;

private:
    std::weak_ptr<au3::Au3Track> m_track;
};
}
