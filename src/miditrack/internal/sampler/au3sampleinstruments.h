/*
* Audacity: A Digital Audio Editor
*
* daw/main: ISampleInstruments on the au3 project ("Make MIDI instrument from audio").
*/
#pragma once

#include <memory>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "context/iglobalcontext.h"
#include "trackedit/iprojecthistory.h"
#include "trackedit/iselectioncontroller.h"
#include "trackedit/internal/itracknavigationcontroller.h"

#include "../../imidilibrary.h"
#include "../../imiditracknotes.h"
#include "../../isampleinstruments.h"
#include "sampleinstrumentbuilder.h"

namespace au::miditrack {
class MidiLiveMonitor;

class Au3SampleInstruments : public ISampleInstruments, public muse::async::Asyncable, public muse::Contextable
{
    muse::GlobalInject<IMidiLibrary> midiLibrary;

    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<trackedit::IProjectHistory> projectHistory{ this };
    muse::ContextInject<trackedit::ISelectionController> selectionController{ this };
    muse::ContextInject<trackedit::ITrackNavigationController> trackNavigationController{ this };
    muse::ContextInject<IMidiTrackNotes> midiTrackNotes{ this };

public:
    Au3SampleInstruments(const muse::modularity::ContextPtr& ctx, std::shared_ptr<MidiLiveMonitor> liveMonitor)
        : muse::Contextable(ctx), m_liveMonitor(std::move(liveMonitor)) {}
    ~Au3SampleInstruments() override;

    SampleSourceInfo sourceInfo(trackedit::TrackId trackId) const override;
    std::vector<float> peaks(trackedit::TrackId trackId, double start, double end, int buckets) const override;
    SampleAnalysis analyze(trackedit::TrackId trackId, double start, double end, const SampleInstrumentSettings& settings) const override;

    muse::Ret startPreview(trackedit::TrackId trackId, double start, double end, const SampleInstrumentSettings& settings) override;
    void previewNote(int key, bool on) override;
    void stopPreview() override;

    muse::RetVal<std::string> createInstrument(trackedit::TrackId trackId, double start, double end,
                                               const SampleInstrumentSettings& settings, bool newMidiTrack) override;

    muse::RetVal<SampleInstrumentSettings> openSavedInstrument(const std::string& path) override;
    void closeSavedInstrument() override;

private:
    //! The track's audio in [start, end), clamped to MAX_SAMPLE_SECONDS; empty if it isn't an audio track
    sampler::SampleAudio readAudio(trackedit::TrackId trackId, double start, double end) const;
    void removePreviewFile();

    std::shared_ptr<MidiLiveMonitor> m_liveMonitor;
    //! The instrument being edited (SAVED_INSTRUMENT_SOURCE)
    std::string m_savedPath;
    std::string m_savedName;
    sampler::SampleAudio m_savedAudio;
    std::string m_previewFile;
    int m_previewCounter = 0;
};
}
