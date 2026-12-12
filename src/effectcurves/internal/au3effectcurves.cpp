/*
* Audacity: A Digital Audio Editor
*
* daw/main: effect curves on audio clips and MIDI loop boxes (ADR-0015)
*/
#include "au3effectcurves.h"

#include <algorithm>
#include <random>

#include "framework/global/log.h"
#include "framework/global/translation.h"

#include "au3-clip-processing/EffectCurveSpline.h"
#include "au3-note-track/MidiLoopRegions.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-project/Project.h"
#include "au3-realtime-effects/RealtimeEffectList.h"
#include "au3-realtime-effects/RealtimeEffectState.h"
#include "au3-track/Track.h"
#include "au3-wave-track/WaveClip.h"
#include "au3-wave-track/WaveClipEffectCurves.h"
#include "au3-wave-track/WaveTrack.h"

#include "au3wrap/internal/domaccessor.h"

#include "effectcurveschedules.h"

using namespace au::effectcurves;
using namespace au::au3;

namespace {
uint64_t newCurveId()
{
    // Below 2^53, so the id survives anything that reads numbers as doubles
    static std::mt19937_64 rng { std::random_device {}() };
    uint64_t id = 0;
    while (id == 0) {
        id = rng() & ((uint64_t(1) << 53) - 1);
    }
    return id;
}

std::shared_ptr<WaveClip> findClip(Track& track, int64_t clipId)
{
    auto* waveTrack = dynamic_cast<WaveTrack*>(&track);
    return waveTrack ? DomAccessor::findWaveClip(waveTrack, clipId) : nullptr;
}

MidiLoopRegions::Region* findRegion(Track& track, int regionIndex)
{
    auto* noteTrack = dynamic_cast<NoteTrack*>(&track);
    if (!noteTrack || regionIndex < 0) {
        return nullptr;
    }
    auto& regions = MidiLoopRegions::Get(*noteTrack).regions;
    return static_cast<size_t>(regionIndex) < regions.size() ? &regions[static_cast<size_t>(regionIndex)] : nullptr;
}
}

void Au3EffectCurves::init()
{
    if (globalContext()) {
        globalContext()->currentTrackeditProjectChanged().onNotify(this, [this]() { rebuildAll(); });
        globalContext()->currentProjectChanged().onNotify(this, [this]() { rebuildAll(); });
    }
    // Undo, redo, moving, trimming, splitting, deleting clips or boxes: follow them all
    if (projectHistory()) {
        projectHistory()->historyChanged().onReceive(this, [this](const auto&) { rebuildAll(); });
    }
    if (realtimeEffectService()) {
        // The effect of a curve removed or switched off in the track's effect stack: redraw the curves
        realtimeEffectService()->realtimeEffectRemoved().onReceive(this, [this](auto, auto) { m_curvesChanged.notify(); });
        realtimeEffectService()->isActiveChanged().onReceive(this, [this](auto) { m_curvesChanged.notify(); });
    }
    rebuildAll();
}

AudacityProject* Au3EffectCurves::au3Project() const
{
    const auto project = globalContext() ? globalContext()->currentProject() : nullptr;
    return project ? reinterpret_cast<AudacityProject*>(project->au3ProjectPtr()) : nullptr;
}

Track* Au3EffectCurves::findTrack(trackedit::TrackId trackId) const
{
    auto* project = au3Project();
    return project ? DomAccessor::findTrack(*project, Au3TrackId(trackId)) : nullptr;
}

std::shared_ptr<RealtimeEffectState> Au3EffectCurves::findState(Track& track, uint64_t curveId) const
{
    auto& list = RealtimeEffectList::Get(track);
    for (size_t i = 0, count = list.GetStatesCount(); i < count; ++i) {
        auto state = list.GetStateAt(i);
        if (state && state->GetCurveId() == curveId) {
            return state;
        }
    }
    return nullptr;
}

std::vector<double>* Au3EffectCurves::findPoints(const EffectCurveOwner& owner, uint64_t curveId) const
{
    Track* track = findTrack(owner.trackId);
    if (!track) {
        return nullptr;
    }
    if (owner.isClip()) {
        if (const auto clip = findClip(*track, owner.clipId)) {
            for (auto& curve : WaveClipEffectCurves::Get(*clip).curves) {
                if (curve.id == curveId) {
                    return &curve.points;
                }
            }
        }
    } else if (auto* region = findRegion(*track, owner.regionIndex)) {
        for (auto& curve : region->effectCurves) {
            if (curve.id == curveId) {
                return &curve.points;
            }
        }
    }
    return nullptr;
}

bool Au3EffectCurves::trackUsesCurve(Track& track, uint64_t curveId) const
{
    if (auto* waveTrack = dynamic_cast<WaveTrack*>(&track)) {
        for (const auto& clip : waveTrack->Intervals()) {
            for (const auto& curve : WaveClipEffectCurves::Get(*clip).curves) {
                if (curve.id == curveId) {
                    return true;
                }
            }
        }
    } else if (auto* noteTrack = dynamic_cast<NoteTrack*>(&track)) {
        for (const auto& region : MidiLoopRegions::Get(*noteTrack).regions) {
            for (const auto& curve : region.effectCurves) {
                if (curve.id == curveId) {
                    return true;
                }
            }
        }
    }
    return false;
}

std::vector<EffectCurveInfo> Au3EffectCurves::curves(trackedit::TrackId trackId, int64_t clipId) const
{
    std::vector<EffectCurveInfo> result;
    Track* track = findTrack(trackId);
    if (!track) {
        return result;
    }
    auto describe = [this, track](EffectCurveInfo& info) {
        if (const auto state = findState(*track, info.curveId)) {
            info.hasEffect = true;
            info.effectActive = realtimeEffectService() ? realtimeEffectService()->isActive(state) : true;
            if (realtimeEffectService()) {
                info.effectName = realtimeEffectService()->effectName(state).value_or(std::string());
            }
        }
    };

    if (clipId >= 0) {
        const auto clip = findClip(*track, clipId);
        if (!clip) {
            return result;
        }
        const auto& curves = WaveClipEffectCurves::Get(*clip);
        const double origin = curves.originTime();
        for (const auto& curve : curves.curves) {
            EffectCurveInfo info;
            info.curveId = curve.id;
            info.owner = { trackId, clipId, -1 };
            info.start = origin + curve.rangeStart;
            info.end = origin + curve.rangeEnd;
            info.visibleStart = std::max(info.start, clip->GetPlayStartTime());
            info.visibleEnd = std::min(info.end, clip->GetPlayEndTime());
            info.points = curve.points;
            describe(info);
            result.push_back(std::move(info));
        }
        return result;
    }

    if (auto* noteTrack = dynamic_cast<NoteTrack*>(track)) {
        const auto& regions = MidiLoopRegions::Get(*noteTrack).regions;
        for (size_t i = 0; i < regions.size(); ++i) {
            for (const auto& curve : regions[i].effectCurves) {
                EffectCurveInfo info;
                info.curveId = curve.id;
                info.owner = { trackId, -1, static_cast<int>(i) };
                info.start = info.visibleStart = regions[i].start;
                info.end = info.visibleEnd = regions[i].end;
                info.points = curve.points;
                describe(info);
                result.push_back(std::move(info));
            }
        }
    }
    return result;
}

bool Au3EffectCurves::addCurve(const EffectCurveOwner& owner, const std::string& effectId)
{
    Track* track = findTrack(owner.trackId);
    if (!track || !realtimeEffectService()) {
        return false;
    }
    const uint64_t id = newCurveId();

    // The curve first, so that the undo step the effect service pushes, and the views that refresh on it, have it
    std::function<void()> undoCurve;
    if (owner.isClip()) {
        const auto clip = findClip(*track, owner.clipId);
        if (!clip) {
            return false;
        }
        auto& curves = WaveClipEffectCurves::Get(*clip);
        const double origin = curves.originTime();
        curves.curves.push_back({ id, clip->GetPlayStartTime() - origin, clip->GetPlayEndTime() - origin, effectcurve::defaultPoints() });
        undoCurve = [&curves, id] {
            std::erase_if(curves.curves, [id](const ClipEffectCurve& c) { return c.id == id; });
        };
    } else if (auto* region = findRegion(*track, owner.regionIndex)) {
        region->effectCurves.push_back({ id, effectcurve::defaultPoints() });
        undoCurve = [region, id] {
            std::erase_if(region->effectCurves, [id](const MidiLoopRegions::EffectCurve& c) { return c.id == id; });
        };
    } else {
        return false;
    }

    const auto state = realtimeEffectService()->addRealtimeEffect(owner.trackId, muse::String::fromStdString(effectId));
    if (!state) {
        undoCurve();
        LOGW() << "could not add the effect of an effect curve: " << effectId;
        return false;
    }
    state->SetCurveId(id);
    applySchedules(*track);
    // Put the curve id into the undo step the effect service has just pushed
    projectHistory()->modifyState();
    m_curvesChanged.notify();

    if (effectViewController()) {
        effectViewController()->showEffect(state);
    }
    return true;
}

void Au3EffectCurves::removeCurve(const EffectCurveOwner& owner, uint64_t curveId)
{
    Track* track = findTrack(owner.trackId);
    if (!track) {
        return;
    }
    bool removed = false;
    if (owner.isClip()) {
        if (const auto clip = findClip(*track, owner.clipId)) {
            removed = std::erase_if(WaveClipEffectCurves::Get(*clip).curves, [curveId](const ClipEffectCurve& c) { return c.id == curveId; }) > 0;
        }
    } else if (auto* region = findRegion(*track, owner.regionIndex)) {
        removed = std::erase_if(region->effectCurves, [curveId](const MidiLoopRegions::EffectCurve& c) { return c.id == curveId; }) > 0;
    }
    if (!removed) {
        return;
    }

    const auto state = findState(*track, curveId);
    if (state && !trackUsesCurve(*track, curveId) && realtimeEffectService()) {
        // Pushes the undo step (with the curve gone too)
        realtimeEffectService()->removeRealtimeEffect(owner.trackId, state);
    } else {
        projectHistory()->pushHistoryState(
            //: History entry: an effect curve was removed from an audio clip or a MIDI pattern
            muse::trc("effectcurves", "Removed effect curve"),
            muse::trc("effectcurves", "Remove effect curve"));
    }
    applySchedules(*track);
    m_curvesChanged.notify();
}

void Au3EffectCurves::setCurvePoints(const EffectCurveOwner& owner, uint64_t curveId, const std::vector<double>& points, bool commit)
{
    auto* stored = findPoints(owner, curveId);
    if (!stored || !effectcurve::isValid(points)) {
        return;
    }
    std::vector<double> clamped = points;
    for (double& p : clamped) {
        p = std::clamp(p, 0.0, 1.0);
    }
    const bool changed = *stored != clamped;
    *stored = std::move(clamped);
    if (Track* track = findTrack(owner.trackId)) {
        applySchedules(*track);
    }
    if (commit) {
        projectHistory()->pushHistoryState(
            //: History entry: the dot curve of an effect curve was reshaped
            muse::trc("effectcurves", "Changed effect curve"),
            muse::trc("effectcurves", "Change effect curve"));
    }
    if (changed || commit) {
        m_curvesChanged.notify();
    }
}

void Au3EffectCurves::showCurveEffect(trackedit::TrackId trackId, uint64_t curveId)
{
    Track* track = findTrack(trackId);
    if (!track || !effectViewController()) {
        return;
    }
    if (const auto state = findState(*track, curveId)) {
        effectViewController()->showEffect(state);
    }
}

muse::async::Notification Au3EffectCurves::curvesChanged() const
{
    return m_curvesChanged;
}

void Au3EffectCurves::rebuildAll()
{
    auto* project = au3Project();
    if (!project) {
        return;
    }
    for (Track* track : TrackList::Get(*project)) {
        applySchedules(*track);
    }
    m_curvesChanged.notify();
}

void Au3EffectCurves::rebuild(trackedit::TrackId trackId)
{
    if (Track* track = findTrack(trackId)) {
        applySchedules(*track);
    }
}
