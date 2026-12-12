/*
* Audacity: A Digital Audio Editor
*
* daw/main: "Make MIDI instrument from audio" (audio track menu): reads part of an audio track,
* previews it as an instrument on the live synth, and saves it as a sampled instrument.
*/
#pragma once

#include <string>
#include <vector>

#include "framework/global/modularity/imoduleinterface.h"
#include "framework/global/types/ret.h"
#include "framework/global/types/retval.h"

#include "trackedit/trackedittypes.h"

#include "samplertypes.h"

namespace au::miditrack {
//! Pass as the track id to work on the instrument opened with openSavedInstrument() (editing it)
constexpr trackedit::TrackId SAVED_INSTRUMENT_SOURCE = -1000;

struct SampleSourceInfo {
    bool valid = false;     //!< false: not an audio track
    std::string trackName;
    double rate = 44100.0;
    int channels = 1;
    double trackStart = 0.0; //!< where the track's audio starts and ends
    double trackEnd = 0.0;
    bool hasSelection = false; //!< a time range is selected on this track
    double selectionStart = 0.0;
    double selectionEnd = 0.0;
    double tempo = 120.0; //!< the project's
};

struct SampleAnalysis {
    int detectedKey = -1;            //!< the pitch of the range as a MIDI key; -1 if it has no clear pitch
    std::vector<double> sliceTimes;  //!< sliced mode: where each slice starts, in seconds from the range start
    double peakDb = -200.0;          //!< loudest sample of the instrument (after normalize and volume), dBFS
};

class ISampleInstruments : MODULE_EXPORT_INTERFACE
{
    INTERFACE_ID(ISampleInstruments)
public:
    virtual ~ISampleInstruments() = default;

    virtual SampleSourceInfo sourceInfo(trackedit::TrackId trackId) const = 0;

    //! For drawing the waveform: `buckets` (min, max) pairs over [start, end), all channels mixed
    virtual std::vector<float> peaks(trackedit::TrackId trackId, double start, double end, int buckets) const = 0;

    virtual SampleAnalysis analyze(trackedit::TrackId trackId, double start, double end,
                                   const SampleInstrumentSettings& settings) const = 0;

    //! Play the instrument these settings would make from the MIDI keyboard and previewNote(), until stopPreview()
    virtual muse::Ret startPreview(trackedit::TrackId trackId, double start, double end, const SampleInstrumentSettings& settings) = 0;
    virtual void previewNote(int key, bool on) = 0;
    virtual void stopPreview() = 0;

    //! Saves the instrument in the library; with `newMidiTrack`, also adds a MIDI track that plays it
    //! (one undo step). With SAVED_INSTRUMENT_SOURCE it replaces the opened instrument (moved if the
    //! name or category changed). @return the instrument's path
    virtual muse::RetVal<std::string> createInstrument(trackedit::TrackId trackId, double start, double end,
                                                       const SampleInstrumentSettings& settings, bool newMidiTrack) = 0;

    //! Edit a saved instrument: its source audio becomes SAVED_INSTRUMENT_SOURCE. @return its settings
    //! (name and category as the library has them now)
    virtual muse::RetVal<SampleInstrumentSettings> openSavedInstrument(const std::string& path) = 0;
    virtual void closeSavedInstrument() = 0;
};
}
