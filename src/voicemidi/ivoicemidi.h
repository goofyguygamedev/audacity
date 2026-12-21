/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030): hum or sing into the microphone and the highlighted
* MIDI track's instrument plays the tune. A MIDI track listens to the voice when its input is
* "Voice (microphone)" (stored as a Microphone track input).
*/
#pragma once

#include <string>

#include "framework/global/async/notification.h"
#include "framework/global/modularity/imoduleinterface.h"

namespace au::voicemidi {
class IVoiceMidi : MODULE_GLOBAL_INTERFACE
{
    INTERFACE_ID(IVoiceMidi)
public:
    virtual ~IVoiceMidi() = default;

    // Settings (remembered)
    //! -2..+2 octaves added to the sung notes
    virtual int octaveShift() const = 0;
    virtual void setOctaveShift(int octaves) = 0;
    //! dBFS a sound must pass to play notes, THRESHOLD_MIN_DB..THRESHOLD_MAX_DB
    static constexpr double THRESHOLD_MIN_DB = -70.0;
    static constexpr double THRESHOLD_MAX_DB = -10.0;
    virtual double thresholdDb() const = 0;
    virtual void setThresholdDb(double db) = 0;
    virtual muse::async::Notification settingsChanged() const = 0;

    // Live state (poll these; they change many times a second)
    //! The microphone is open and the tune is followed
    virtual bool isListening() const = 0;
    //! The microphone's name, while listening
    virtual std::string deviceName() const = 0;
    //! Why the microphone couldn't be opened, empty when fine
    virtual std::string lastError() const = 0;
    virtual muse::async::Notification listeningChanged() const = 0;
    //! dBFS of the voice now (-120 when silent)
    virtual double levelDb() const = 0;
    //! The note playing now (after the octave shift), -1 when none
    virtual int playingNote() const = 0;
};
}
