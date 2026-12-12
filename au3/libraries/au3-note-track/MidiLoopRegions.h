/*
* Audacity: A Digital Audio Editor
*
* daw/main: the loop boxes of a MIDI track (start, end, loop length in seconds), saved with the
* project as the fork-only "daw_regions" attribute ("start,end,loop;..."), copied with the track
* so undo/redo restore them. Each box's name (the pattern or file it came from) is in
* "daw_region_names" (percent-encoded, ';'-separated, same order). Upstream Audacity ignores both.
*/
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "au3-track/Track.h"
#include "au3-track/TrackAttachment.h"

class NOTE_TRACK_API MidiLoopRegions final : public TrackAttachment
{
public:
    // daw/main: an effect curve of a box: how much of the track effect with curve id `id` is heard
    // across the box (see `effectcurve::evaluate`). Saved as the 8th field of the box in "daw_regions".
    struct EffectCurve {
        uint64_t id = 0;
        std::vector<double> points;
        bool operator==(const EffectCurve&) const = default;
    };

    struct Region {
        double start = 0.0;
        double end = 0.0;
        double loopLength = 0.0;
        double fadeIn = 0.0;               //!< seconds from the start
        double fadeOut = 0.0;              //!< seconds before the end
        std::vector<double> fadeInCurve;   //!< FadeSpline points (empty: linear)
        std::vector<double> fadeOutCurve;
        std::string name;                  //!< the pattern or file it came from
        std::vector<EffectCurve> effectCurves; //!< daw/main: effect curves spanning the box
    };

    static MidiLoopRegions& Get(Track& track);
    static const MidiLoopRegions& Get(const Track& track);

    explicit MidiLoopRegions(Track& track);

    void CopyTo(Track& track) const override;
    void Reparent(const std::shared_ptr<Track>& parent) override;
    void WriteXMLAttributes(XMLWriter& writer) const override;
    bool HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView) override;

    std::vector<Region> regions;

private:
    void ApplyPendingNames();
    std::vector<std::string> m_pendingNames; //!< daw_region_names while reading a project
};
