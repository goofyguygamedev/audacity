/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030): its own low-latency PortAudio input stream (separate
* from recording), followed by a VoiceTracker in the stream's callback; the notes go straight to the
* live synth's voice queue, so they never wait for the UI thread.
*/
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "framework/global/async/asyncable.h"

#include "../ivoicemidi.h"
#include "../voicetracker.h"

namespace au::voicemidi {
struct TimedVoiceNote {
    int pitch = 60;
    int velocity = 0; //!< 0 = the note ended
    double time = 0.0; //!< steady clock, seconds
};

struct SungNote {
    int pitch = 60;
    int velocity = 0;        //!< 0 = the note ended
    double secondsAgo = 0.0; //!< when it was sung, before the call that returned it
};

class VoiceInput : public IVoiceMidi, public muse::async::Asyncable
{
public:
    VoiceInput();
    ~VoiceInput() override;

    void init();
    //! Main thread: open the microphone `deviceName` (as audio setup lists it; "" = the system
    //! default input) and play what it hears. Replaces a stream that is already open.
    bool start(const std::string& deviceName);
    //! Main thread: close the microphone; the note sounding stops
    void stop();
    //! The highlighted track is muted, or another track is soloed: the voice is still followed
    //! (meter, notes heard, recording) but plays no sound. Any thread.
    void setSilenced(bool silenced);
    //! Main thread: the highlighted track's key (tonic -1 = none), for key correction
    void setSongKey(int tonic, bool minor);

    int octaveShift() const override;
    void setOctaveShift(int octaves) override;
    double thresholdDb() const override;
    void setThresholdDb(double db) override;
    double sensitivity() const override;
    void setSensitivity(double sensitivity) override;
    Correction correction() const override;
    void setCorrection(Correction correction) override;
    bool useSongKey() const override;
    void setUseSongKey(bool use) override;
    int keyTonic() const override;
    void setKeyTonic(int tonic) override;
    int scale() const override;
    void setScale(int scale) override;
    int pickedNotes() const override;
    void setPickedNotes(int mask) override;
    int lowNote() const override;
    int highNote() const override;
    void setRange(int low, int high) override;
    bool noteLimitEnabled() const override;
    void setNoteLimitEnabled(bool enabled) override;
    int noteLimitCount() const override;
    void setNoteLimitCount(int count) override;
    double noteLimitSeconds() const override;
    void setNoteLimitSeconds(double seconds) override;
    muse::async::Notification settingsChanged() const override;

    int songKeyTonic() const override;
    bool songKeyMinor() const override;
    int allowedNotes() const override;

    bool isListening() const override;
    std::string deviceName() const override;
    std::string lastError() const override;
    muse::async::Notification listeningChanged() const override;
    double levelDb() const override;
    int playingNote() const override;
    double heardPitch() const override;

    //! Main thread: the notes sung since the last call (in order), appended to `out`; for recording
    size_t takeSungNotes(std::vector<SungNote>& out);

    //! The tracker settings the current settings make
    VoiceTrackerSettings trackerSettings() const;

    struct Impl;

private:
    void applySettings();
    void fail(const std::string& error);

    std::unique_ptr<Impl> m_impl;
    muse::async::Notification m_settingsChanged;
    muse::async::Notification m_listeningChanged;
    std::string m_device;
    std::string m_error;
    int m_songTonic = -1;
    bool m_songMinor = false;
};
}
