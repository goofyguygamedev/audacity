/*
* Audacity: A Digital Audio Editor
*
* daw/main: records notes from sources other than the MIDI keyboard into armed MIDI tracks
* (the voice: ADR-0030).
*/
#pragma once

#include "framework/global/modularity/imoduleinterface.h"

namespace au::miditrack {
class IMidiRecorder : MODULE_CONTEXT_INTERFACE
{
    INTERFACE_ID(IMidiRecorder)
public:
    virtual ~IMidiRecorder() = default;

    //! A take (MIDI only, or along with an audio recording) is being recorded
    virtual bool isRecording() const = 0;
    //! A sung note started (velocity 1..127) or ended (velocity 0) `secondsAgo` before now. Goes to
    //! the armed MIDI tracks whose input is the voice; ignored when nothing is being recorded.
    virtual void addVoiceNote(int pitch, int velocity, double secondsAgo) = 0;
};
}
