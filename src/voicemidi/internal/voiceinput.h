/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030): its own low-latency PortAudio input stream (separate
* from recording), followed by a VoiceTracker in the stream's callback; the notes go straight to the
* live synth's voice queue, so they never wait for the UI thread.
*/
#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "framework/global/async/asyncable.h"

#include "../ivoicemidi.h"

namespace au::voicemidi {
class VoiceTracker;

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

    int octaveShift() const override;
    void setOctaveShift(int octaves) override;
    double thresholdDb() const override;
    void setThresholdDb(double db) override;
    muse::async::Notification settingsChanged() const override;

    bool isListening() const override;
    std::string deviceName() const override;
    std::string lastError() const override;
    muse::async::Notification listeningChanged() const override;
    double levelDb() const override;
    int playingNote() const override;

    struct Impl;

private:
    void applySettings();
    void fail(const std::string& error);

    std::unique_ptr<Impl> m_impl;
    muse::async::Notification m_settingsChanged;
    muse::async::Notification m_listeningChanged;
    std::string m_device;
    std::string m_error;
};
}
