/*
* Audacity: A Digital Audio Editor
*
* daw/main: plays the MIDI keyboard live through the highlighted MIDI track's sound.
*/
#pragma once

#include <memory>

class QTimer;

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "context/iglobalcontext.h"
#include "trackedit/iselectioncontroller.h"
#include "trackedit/internal/itracknavigationcontroller.h"
#include "record/irecordtrackinputs.h"

#include "../imidiinputdevices.h"
#include "../imidilibrary.h"
#include "../imiditracknotes.h"
#include "../imidilivemonitor.h"

namespace au::miditrack {
class MidiLiveMonitor : public IMidiLiveMonitor, public muse::async::Asyncable, public muse::Contextable
{
    muse::GlobalInject<IMidiInputDevices> midiInputDevices;
    muse::GlobalInject<IMidiLibrary> midiLibrary;

    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<trackedit::ISelectionController> selectionController{ this };
    muse::ContextInject<trackedit::ITrackNavigationController> trackNavigationController{ this };
    muse::ContextInject<IMidiTrackNotes> midiTrackNotes{ this };
    muse::ContextInject<record::IRecordTrackInputs> trackInputs{ this };

public:
    MidiLiveMonitor(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    void init();
    void deinit();

    //! While a preview sound is set, the keyboard plays it whatever track is highlighted
    //! ("Make MIDI instrument from audio"); an empty path goes back to the highlighted track.
    //! @return false if the sound couldn't be loaded
    bool setPreviewSound(const std::string& soundFontPath);

    // daw/main: IMidiLiveMonitor (ADR-0030)
    trackedit::TrackId monitoredTrack() const override { return m_track; }
    muse::async::Notification monitoredTrackChanged() const override { return m_monitoredTrackChanged; }

private:
    //! Re-evaluate which track is highlighted and load its sound; tells when the track changed
    void update();
    void updateSound();
    void subscribeToProject();
    //! daw/main: give the live stream copies of the highlighted track's (and the master's) realtime
    //! effects, and keep their settings in step (polled, so adds/removes/undo/bypass all follow)
    void syncEffects();

    std::unique_ptr<QTimer> m_effectsTimer;

    trackedit::TrackId m_track = trackedit::INVALID_TRACK;
    std::string m_soundFont;
    int m_bank = -1;
    int m_program = -1;
    bool m_preview = false;
    muse::async::Notification m_monitoredTrackChanged;
};
}
