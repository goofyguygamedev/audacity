/*
* Audacity: A Digital Audio Editor
*
* daw/main: connected MIDI keyboards/controllers.
*/
#pragma once

#include <vector>

#include "framework/global/async/channel.h"
#include "framework/global/async/notification.h"
#include "framework/global/modularity/imoduleinterface.h"

#include "midiinputtypes.h"

namespace au::miditrack {
class IMidiInputDevices : MODULE_GLOBAL_INTERFACE
{
    INTERFACE_ID(IMidiInputDevices)
public:
    virtual ~IMidiInputDevices() = default;

    //! Connected MIDI input devices (without the "No device" placeholder)
    virtual std::vector<MidiInputDevice> devices() const = 0;
    virtual muse::async::Notification devicesChanged() const = 0;

    //! The device MIDI tracks listen to; empty when none is connected
    virtual MidiInputDevice currentDevice() const = 0;
    //! Choose a device by name and remember it; an empty name means automatic (first connected)
    virtual void setCurrentDevice(const std::string& name) = 0;
    virtual muse::async::Notification currentDeviceChanged() const = 0;

    //! Note-on events from the current device: (pitch 0..127, velocity 1..127). Sent on the main thread.
    virtual muse::async::Channel<int, int> noteOn() const = 0;
    //! Every note on/off, controller and pitch-bend message from the current device. Sent on the main thread.
    virtual muse::async::Channel<MidiInputEvent> events() const = 0;
};
}
