/*
* Audacity: A Digital Audio Editor
*
* daw/main: effect curves (ADR-0015)
*/
#include "effectcurveschedules.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "au3-clip-processing/EffectCurveSpline.h"
#include "au3-note-track/MidiLoopRegions.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-realtime-effects/RealtimeEffectList.h"
#include "au3-realtime-effects/RealtimeEffectState.h"
#include "au3-wave-track/WaveClip.h"
#include "au3-wave-track/WaveClipEffectCurves.h"
#include "au3-wave-track/WaveTrack.h"

namespace au::effectcurves {
size_t tableSizeFor(double seconds)
{
    return static_cast<size_t>(std::clamp(std::ceil(std::max(0.0, seconds) * 200.0), 64.0, 16384.0));
}

std::map<uint64_t, EffectCurveSchedule> buildSchedules(const Track& track)
{
    std::map<uint64_t, EffectCurveSchedule> result;

    if (const auto* waveTrack = dynamic_cast<const WaveTrack*>(&track)) {
        for (const auto& clip : const_cast<WaveTrack*>(waveTrack)->Intervals()) {
            const auto& curves = WaveClipEffectCurves::Get(*clip);
            if (curves.curves.empty()) {
                continue;
            }
            const double origin = curves.originTime();
            const double playStart = clip->GetPlayStartTime();
            const double playEnd = clip->GetPlayEndTime();
            for (const auto& curve : curves.curves) {
                const double a = origin + curve.rangeStart;
                const double b = origin + curve.rangeEnd;
                const double s = std::max(a, playStart);
                const double e = std::min(b, playEnd);
                if (!(b > a) || !(e > s)) {
                    continue;
                }
                EffectCurveSchedule::Segment segment;
                segment.start = s;
                segment.end = e;
                segment.table = effectcurve::sampleTable(curve.points, (s - a) / (b - a), (e - a) / (b - a), tableSizeFor(e - s));
                result[curve.id].segments.push_back(std::move(segment));
            }
        }
    } else if (const auto* noteTrack = dynamic_cast<const NoteTrack*>(&track)) {
        for (const auto& region : MidiLoopRegions::Get(*noteTrack).regions) {
            if (!(region.end > region.start)) {
                continue;
            }
            for (const auto& curve : region.effectCurves) {
                EffectCurveSchedule::Segment segment;
                segment.start = region.start;
                segment.end = region.end;
                segment.table = effectcurve::sampleTable(curve.points, 0.0, 1.0, tableSizeFor(region.end - region.start));
                result[curve.id].segments.push_back(std::move(segment));
            }
        }
    }
    return result;
}

void applySchedules(Track& track)
{
    auto& list = RealtimeEffectList::Get(track);
    const size_t count = list.GetStatesCount();
    bool any = false;
    for (size_t i = 0; i < count; ++i) {
        any = any || list.GetStateAt(i)->IsCurveDriven();
    }
    if (!any) {
        return;
    }
    auto schedules = buildSchedules(track);
    for (size_t i = 0; i < count; ++i) {
        const auto state = list.GetStateAt(i);
        if (!state->IsCurveDriven()) {
            continue;
        }
        auto it = schedules.find(state->GetCurveId());
        auto schedule = std::make_shared<EffectCurveSchedule>();
        if (it != schedules.end()) {
            *schedule = it->second;
        }
        state->SetCurveSchedule(std::move(schedule));
    }
}
}
