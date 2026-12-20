/*
* Audacity: A Digital Audio Editor
*
* daw/main: IAudioToMidi on the au3 project
*/
#pragma once

#include <atomic>
#include <memory>
#include <thread>

#include "framework/global/iglobalconfiguration.h"
#include "framework/global/modularity/ioc.h"
#include "framework/toast/itoastservice.h"

#include "context/iglobalcontext.h"
#include "miditrack/imiditracknotes.h"
#include "trackedit/internal/itracknavigationcontroller.h"
#include "trackedit/iprojecthistory.h"
#include "trackedit/iselectioncontroller.h"

#include "../iaudiotomidi.h"
#include "pitchmodel.h"

namespace au::songtomidi {
class AudioToMidi : public IAudioToMidi, public muse::Contextable
{
    muse::GlobalInject<muse::IGlobalConfiguration> globalConfiguration;
    muse::GlobalInject<muse::toast::IToastService> toastService;

    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<trackedit::IProjectHistory> projectHistory{ this };
    muse::ContextInject<trackedit::ISelectionController> selectionController{ this };
    muse::ContextInject<trackedit::ITrackNavigationController> trackNavigationController{ this };
    muse::ContextInject<miditrack::IMidiTrackNotes> midiTrackNotes{ this };

public:
    explicit AudioToMidi(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}
    ~AudioToMidi() override;

    muse::Ret start(trackedit::TrackId trackId, double start, double end, TranscribeSettings settings) override;
    void cancel() override;
    bool isRunning() const override;

    muse::async::Channel<double> progressChanged() const override;
    muse::async::Channel<muse::Ret> finished() const override;

private:
    //! One conversion. The worker keeps it alive; `stop` is how the main thread disowns it
    struct Job {
        std::atomic<bool> stop { false };
        std::string trackName;
        double start = 0.0;
        double end = 0.0;
        TranscribeSettings settings;
        Transcription result;
        bool readFailed = false;
    };

    void finish(const std::shared_ptr<Job>& job);
    muse::Ret addTrack(const Job& job);

    std::shared_ptr<PitchModel> m_model;
    std::shared_ptr<Job> m_job;
    std::thread m_worker;

    muse::async::Channel<double> m_progressChanged;
    muse::async::Channel<muse::Ret> m_finished;
};
}
