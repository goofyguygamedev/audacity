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
//! Which notes the voice may play
enum class Correction {
    Off = 0,   //!< every note (chromatic)
    Key = 1,   //!< the notes of a key and scale
    Notes = 2, //!< picked notes only
};

class IVoiceMidi : MODULE_GLOBAL_INTERFACE
{
    INTERFACE_ID(IVoiceMidi)
public:
    virtual ~IVoiceMidi() = default;

    // Settings (remembered; global)
    //! -2..+2 octaves added to the sung notes
    virtual int octaveShift() const = 0;
    virtual void setOctaveShift(int octaves) = 0;
    //! dBFS a sound must pass to play notes, THRESHOLD_MIN_DB..THRESHOLD_MAX_DB
    static constexpr double THRESHOLD_MIN_DB = -70.0;
    static constexpr double THRESHOLD_MAX_DB = -10.0;
    virtual double thresholdDb() const = 0;
    virtual void setThresholdDb(double db) = 0;
    //! 0..1: how fast the voice is followed (0 = steady, ignores wobbles; 1 = quick runs)
    virtual double sensitivity() const = 0;
    virtual void setSensitivity(double sensitivity) = 0;

    // Key correction
    virtual Correction correction() const = 0;
    virtual void setCorrection(Correction correction) = 0;
    //! Correction::Key: the song's key (the track's own, else the project's) or keyTonic()
    virtual bool useSongKey() const = 0;
    virtual void setUseSongKey(bool use) = 0;
    //! 0 = C .. 11 = B
    virtual int keyTonic() const = 0;
    virtual void setKeyTonic(int tonic) = 0;
    //! A ScaleKind (voicetracker.h), or SCALE_OF_KEY = major or minor as the key is
    static constexpr int SCALE_OF_KEY = -1;
    virtual int scale() const = 0;
    virtual void setScale(int scale) = 0;
    //! Correction::Notes: pitch classes, bit 0 = C .. bit 11 = B
    virtual int pickedNotes() const = 0;
    virtual void setPickedNotes(int mask) = 0;
    //! The played notes stay in this range (sung notes outside move by octaves into it)
    virtual int lowNote() const = 0;
    virtual int highNote() const = 0;
    virtual void setRange(int low, int high) = 0;
    //! Advanced: at most noteLimitCount() note changes per noteLimitSeconds() (off by default)
    virtual bool noteLimitEnabled() const = 0;
    virtual void setNoteLimitEnabled(bool enabled) = 0;
    virtual int noteLimitCount() const = 0; //!< 1..NOTE_LIMIT_MAX_COUNT
    virtual void setNoteLimitCount(int count) = 0;
    virtual double noteLimitSeconds() const = 0; //!< NOTE_LIMIT_MIN_SECONDS..NOTE_LIMIT_MAX_SECONDS
    virtual void setNoteLimitSeconds(double seconds) = 0;
    static constexpr int NOTE_LIMIT_MAX_COUNT = 64;
    static constexpr double NOTE_LIMIT_MIN_SECONDS = 0.1;
    static constexpr double NOTE_LIMIT_MAX_SECONDS = 60.0;
    virtual muse::async::Notification settingsChanged() const = 0;

    //! The highlighted track's key: tonic -1 when the song has no key (then C major is used)
    virtual int songKeyTonic() const = 0;
    virtual bool songKeyMinor() const = 0;
    //! The pitch classes the voice may play now (every one when correction is off)
    virtual int allowedNotes() const = 0;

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
    //! The pitch heard now, as a MIDI note with cents, after the octave shift; 0 when none
    virtual double heardPitch() const = 0;
};
}
