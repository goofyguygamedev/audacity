/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: effect curves on audio clips, see `.ai/DECISIONS.md` (ADR-0015, effect curves)
 */
#pragma once

#include "au3-clip-processing/ClipInterface.h"
#include "au3-utility/Observer.h"

#include <cstdint>
#include <vector>

//! One effect curve of a clip. The effect itself is a `RealtimeEffectState` in the track's effect
//! stack with the same `id` (its "curve id"); the curve says how much of it is heard over time.
struct ClipEffectCurve {
    uint64_t id = 0;
    //! The curve's range, in seconds of play time from the start of the clip's audio (its sequence start,
    //! hidden part included), so that trimming or splitting the clip leaves the curve where it was on the audio
    double rangeStart = 0.0;
    double rangeEnd = 0.0;
    std::vector<double> points; //!< see `effectcurve::evaluate`

    bool operator==(const ClipEffectCurve&) const = default;
};

//! The effect curves of a clip. As a clip attachment, it is copied along with the clip (split, paste,
//! undo history) and saved as the "dawEffectCurves" attribute of the clip (upstream Audacity ignores it).
//! Main thread only.
class WAVE_TRACK_API WaveClipEffectCurves final : public ClipInterfaceAttachment
{
public:
    explicit WaveClipEffectCurves(ClipInterface& clip);

    static WaveClipEffectCurves& Get(ClipInterface& clip);
    static const WaveClipEffectCurves& Get(const ClipInterface& clip);

    std::unique_ptr<ClipInterfaceAttachment> Clone() const override;
    void Reparent(ClipInterface& clip) override;

    void WriteXMLAttributes(XMLWriter& writer) const override;
    bool HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView) override;

    //! Where the clip's audio starts on the timeline (the curve ranges count from there)
    double originTime() const;

    std::vector<ClipEffectCurve> curves;

    //! For tests and the project file: "id/start/end/p p p;..."
    static std::string ToString(const std::vector<ClipEffectCurve>& curves);
    static std::vector<ClipEffectCurve> FromString(std::string_view text);

private:
    ClipInterface* m_clip = nullptr;
    Observer::Subscription m_stretchChangedSubscription;
};
