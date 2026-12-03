/*
* Audacity: A Digital Audio Editor
*/
#pragma once

// daw/main

#include "framework/global/modularity/ioc.h"

#include "context/iglobalcontext.h"
#include "playback/iplaybackcontroller.h"
#include "record/irecordcontroller.h"
#include "trackedit/iprojecthistory.h"

#include "au3wrap/au3types.h"

#include "trackedit/idawclipedits.h"

namespace au::trackedit {
class Au3DawClipEdits : public IDawClipEdits, public muse::Contextable
{
    muse::ContextInject<au::context::IGlobalContext> globalContext{ this };
    muse::ContextInject<au::trackedit::IProjectHistory> projectHistory{ this };
    muse::ContextInject<au::playback::IPlaybackController> playbackController{ this };
    muse::ContextInject<au::record::IRecordController> recordController{ this };

public:
    explicit Au3DawClipEdits(const muse::modularity::ContextPtr& ctx);

    bool setClipFadeCurve(const ClipKey& clipKey, ClipSide side, const std::vector<double>& points, bool completed) override;
    secs_t clipLoopDuration(const ClipKey& clipKey) const override;
    secs_t maxClipLoopLength(const ClipKey& clipKey) const override;
    bool extendClipLoop(const ClipKey& clipKey, secs_t length) override;

private:
    au3::Au3Project* project() const;
    void notifyClipChanged(au3::Au3WaveTrack* track, au3::Au3WaveClip* clip) const;
};
}
