/*
* Audacity: A Digital Audio Editor
*
* daw/main: MIDI input device choice (pure, unit-tested).
*/
#pragma once

#include <string>
#include <vector>

namespace au::miditrack {
//! A channel-voice message from the MIDI keyboard, reduced to what MIDI tracks use
struct MidiInputEvent {
    enum class Type {
        NoteOn,     //!< data1 = pitch, data2 = velocity 1..127
        NoteOff,    //!< data1 = pitch
        Control,    //!< data1 = controller number (64 = sustain), data2 = value
        PitchBend   //!< data1 = 0..16383, 8192 = centre
    };
    Type type = Type::NoteOn;
    int data1 = 0;
    int data2 = 0;
};

struct MidiInputDevice {
    std::string id;   //!< muse::midi device id; unstable across reboots, so the name is what we remember
    std::string name;

    bool operator==(const MidiInputDevice& o) const { return id == o.id && name == o.name; }
};

//! The device to connect to: the one remembered by name if it's connected, else the first real device,
//! else none (-1). `noneId` is the port's "No device" placeholder entry, which is never chosen.
inline int chooseMidiInputDevice(const std::vector<MidiInputDevice>& devices, const std::string& rememberedName,
                                 const std::string& noneId)
{
    int firstReal = -1;
    for (size_t i = 0; i < devices.size(); ++i) {
        if (devices[i].id == noneId) {
            continue;
        }
        if (!rememberedName.empty() && devices[i].name == rememberedName) {
            return static_cast<int>(i);
        }
        if (firstReal < 0) {
            firstReal = static_cast<int>(i);
        }
    }
    return firstReal;
}
}
