/*
* Audacity: A Digital Audio Editor
*/
#include "au3dawclipedits.h"

// daw/main

#include <algorithm>
#include <cmath>
#include <limits>

#include "au3-clip-processing/ClipFades.h"
#include "au3-clip-processing/ClipLoop.h"
#include "au3-clip-processing/FadeSpline.h"
#include "au3-wave-track/WaveClip.h"
#include "au3-wave-track/WaveTrack.h"

#include "au3wrap/internal/domaccessor.h"
#include "au3wrap/internal/domconverter.h"

#include "framework/global/log.h"
#include "framework/global/translation.h"

using namespace au::trackedit;
using namespace au::au3;

namespace {
std::pair<Au3WaveTrack*, std::shared_ptr<Au3WaveClip> > findClip(Au3Project* project, const ClipKey& key)
{
    if (!project) {
        return {};
    }
    Au3WaveTrack* track = DomAccessor::findWaveTrack(*project, Au3TrackId(key.trackId));
    if (!track) {
        return {};
    }
    return { track, DomAccessor::findWaveClip(track, key.itemId) };
}
}

Au3DawClipEdits::Au3DawClipEdits(const muse::modularity::ContextPtr& ctx)
    : muse::Contextable(ctx)
{
}

Au3Project* Au3DawClipEdits::project() const
{
    const auto prj = globalContext()->currentProject();
    return prj ? reinterpret_cast<Au3Project*>(prj->au3ProjectPtr()) : nullptr;
}

void Au3DawClipEdits::notifyClipChanged(Au3WaveTrack* track, Au3WaveClip* clip) const
{
    if (const auto prj = globalContext()->currentTrackeditProject()) {
        prj->notifyAboutClipChanged(DomConverter::clip(track, clip));
    }
}

bool Au3DawClipEdits::setClipFadeCurve(const ClipKey& clipKey, ClipSide side, const std::vector<double>& points, bool completed)
{
    const auto [track, clip] = findClip(project(), clipKey);
    if (!clip || points.empty()) {
        return false;
    }

    FadeSpline spline;
    spline.count = std::min<int>(static_cast<int>(points.size()), FadeSpline::maxPoints);
    for (int i = 0; i < spline.count; ++i) {
        spline.y[i] = static_cast<float>(std::clamp(points[i], 0.0, 1.0));
    }

    // Fades are atomic for the audio thread: no need to stop playback, which then follows the curve live
    auto& fades = ClipFades::Get(*clip);
    if (side == ClipSide::Left) {
        fades.setFadeInSpline(spline);
        fades.setFadeInType(::FadeType::Custom);
    } else {
        fades.setFadeOutSpline(spline);
        fades.setFadeOutType(::FadeType::Custom);
    }
    notifyClipChanged(track, clip.get());

    if (completed) {
        projectHistory()->pushHistoryState(muse::trc("trackedit", "Changed fade curve"),
                                           muse::trc("trackedit", "Changed fade curve"));
    }
    return true;
}

secs_t Au3DawClipEdits::clipLoopDuration(const ClipKey& clipKey) const
{
    const auto [track, clip] = findClip(project(), clipKey);
    if (!clip) {
        return 0.0;
    }
    return ClipLoop::Get(*clip).loopDuration();
}

secs_t Au3DawClipEdits::maxClipLoopLength(const ClipKey& clipKey) const
{
    const auto [track, clip] = findClip(project(), clipKey);
    if (!clip) {
        return 0.0;
    }
    const double start = clip->GetPlayStartTime();
    double nextStart = std::numeric_limits<double>::infinity();
    for (const auto& other : track->Intervals()) {
        if (other.get() == clip.get()) {
            continue;
        }
        const double otherStart = other->GetPlayStartTime();
        if (otherStart > start) {
            nextStart = std::min(nextStart, otherStart);
        }
    }
    return nextStart - start;
}

bool Au3DawClipEdits::extendClipLoop(const ClipKey& clipKey, secs_t length)
{
    if (recordController()->isRecording()) {
        return false;
    }
    playbackController()->stop();

    const auto [track, clip] = findClip(project(), clipKey);
    if (!clip) {
        return false;
    }

    auto& loop = ClipLoop::Get(*clip);
    const double start = clip->GetPlayStartTime();
    const double current = clip->GetPlayEndTime() - start;
    const double unit = loop.loopDuration();
    if (!(unit > 0.0)) {
        return false;
    }
    const double target = std::clamp(length.to_double(), unit, std::max(unit, maxClipLoopLength(clipKey).to_double()));
    const double halfSample = 0.5 / clip->GetRate();
    if (std::abs(target - current) < halfSample) {
        return false;
    }

    // One loop's audio, repeated after a first loop, then cut down to the length
    const auto loopAudio = Au3WaveClip::NewSharedFromRange(*clip, track->GetSampleBlockFactory(), false, true, start, start + unit);
    const int repeats = std::max(1, static_cast<int>(std::ceil(target / unit - 1e-9)));

    clip->ClearRight(start + unit);
    for (int i = 1; i < repeats; ++i) {
        if (!clip->Paste(clip->GetPlayEndTime(), *loopAudio)) {
            LOGE() << "could not repeat the loop of clip " << clipKey.itemId;
            projectHistory()->rollbackState();
            notifyClipChanged(track, clip.get());
            return false;
        }
    }
    if (clip->GetPlayEndTime() > start + target + halfSample) {
        clip->TrimRightTo(start + target);
    }
    loop.setLoopDuration(unit);

    notifyClipChanged(track, clip.get());
    projectHistory()->pushHistoryState(muse::trc("trackedit", "Extend loop"), muse::trc("trackedit", "Extend loop"));
    return true;
}
