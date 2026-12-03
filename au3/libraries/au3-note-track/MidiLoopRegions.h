/*
* Audacity: A Digital Audio Editor
*
* daw/main: the loop boxes of a MIDI track (start, end, loop length in seconds), saved with the
* project as the fork-only "daw_regions" attribute ("start,end,loop;..."), copied with the track
* so undo/redo restore them. Upstream Audacity ignores the attribute.
*/
#pragma once

#include <memory>
#include <vector>

#include "au3-track/Track.h"
#include "au3-track/TrackAttachment.h"

class NOTE_TRACK_API MidiLoopRegions final : public TrackAttachment
{
public:
    struct Region {
        double start = 0.0;
        double end = 0.0;
        double loopLength = 0.0;
        double fadeIn = 0.0;               //!< seconds from the start
        double fadeOut = 0.0;              //!< seconds before the end
        std::vector<double> fadeInCurve;   //!< FadeSpline points (empty: linear)
        std::vector<double> fadeOutCurve;
    };

    static MidiLoopRegions& Get(Track& track);
    static const MidiLoopRegions& Get(const Track& track);

    explicit MidiLoopRegions(Track& track);

    void CopyTo(Track& track) const override;
    void Reparent(const std::shared_ptr<Track>& parent) override;
    void WriteXMLAttributes(XMLWriter& writer) const override;
    bool HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView) override;

    std::vector<Region> regions;
};
