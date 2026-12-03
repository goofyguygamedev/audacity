/*
* Audacity: A Digital Audio Editor
*
* daw/main: connected MIDI keyboards/controllers, auto-connected through muse::midi.
*/
#pragma once

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/midi/imidiinport.h"

#include "../imidiinputdevices.h"

namespace au::miditrack {
class MidiInputDevices : public IMidiInputDevices, public muse::async::Asyncable
{
    muse::GlobalInject<muse::midi::IMidiInPort> midiInPort;

public:
    void init();

    std::vector<MidiInputDevice> devices() const override;
    muse::async::Notification devicesChanged() const override;

    MidiInputDevice currentDevice() const override;
    void setCurrentDevice(const std::string& name) override;
    muse::async::Notification currentDeviceChanged() const override;

    muse::async::Channel<int, int> noteOn() const override;
    muse::async::Channel<MidiInputEvent> events() const override;

private:
    std::vector<MidiInputDevice> allDevices() const;
    void connectPreferred();
    std::string rememberedName() const;

    muse::async::Notification m_devicesChanged;
    muse::async::Notification m_currentDeviceChanged;
    muse::async::Channel<int, int> m_noteOn;
    muse::async::Channel<MidiInputEvent> m_events;
};
}
