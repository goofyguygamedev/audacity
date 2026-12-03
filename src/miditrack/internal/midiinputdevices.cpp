/*
* Audacity: A Digital Audio Editor
*
* daw/main: connected MIDI keyboards/controllers, auto-connected through muse::midi.
*/
#include "midiinputdevices.h"

#include "framework/global/log.h"
#include "framework/global/settings.h"
#include "framework/midi/miditypes.h"

using namespace au::miditrack;

namespace {
const muse::Settings::Key INPUT_DEVICE_NAME("miditrack", "miditrack/inputDeviceName");
}

void MidiInputDevices::init()
{
    muse::settings()->setDefaultValue(INPUT_DEVICE_NAME, muse::Val(std::string()));

    if (!midiInPort()) {
        return;
    }

    midiInPort()->availableDevicesChanged().onNotify(this, [this]() {
        m_devicesChanged.notify();
        // A remembered device was plugged back in, or the current one was removed
        connectPreferred();
    });

    midiInPort()->deviceChanged().onNotify(this, [this]() {
        m_currentDeviceChanged.notify();
    });

    midiInPort()->eventReceived().onReceive(this, [this](muse::midi::tick_t, const muse::midi::Event& e) {
        if (!e.isChannelVoice()) {
            return;
        }
        using Op = muse::midi::Event::Opcode;
        switch (e.opcode()) {
        case Op::NoteOn:
            if (e.velocity7() > 0) {
                m_noteOn.send(static_cast<int>(e.note()), static_cast<int>(e.velocity7()));
                m_events.send({ MidiInputEvent::Type::NoteOn, static_cast<int>(e.note()), static_cast<int>(e.velocity7()) });
            } else { // running-status note-off
                m_events.send({ MidiInputEvent::Type::NoteOff, static_cast<int>(e.note()), 0 });
            }
            break;
        case Op::NoteOff:
            m_events.send({ MidiInputEvent::Type::NoteOff, static_cast<int>(e.note()), 0 });
            break;
        case Op::ControlChange:
            m_events.send({ MidiInputEvent::Type::Control, static_cast<int>(e.index()), static_cast<int>(e.data7()) });
            break;
        case Op::PitchBend:
            m_events.send({ MidiInputEvent::Type::PitchBend, static_cast<int>(e.pitchBend14()), 0 });
            break;
        default:
            break;
        }
    });

    connectPreferred();

    std::string names;
    for (const MidiInputDevice& d : devices()) {
        names += (names.empty() ? "" : ", ") + d.name;
    }
    LOGI() << "MIDI input devices: [" << names << "], using: " << currentDevice().name;
}

std::vector<MidiInputDevice> MidiInputDevices::allDevices() const
{
    std::vector<MidiInputDevice> result;
    if (!midiInPort()) {
        return result;
    }
    for (const muse::midi::MidiDevice& d : midiInPort()->availableDevices()) {
        result.push_back({ d.id, d.name });
    }
    return result;
}

std::vector<MidiInputDevice> MidiInputDevices::devices() const
{
    std::vector<MidiInputDevice> result;
    for (const MidiInputDevice& d : allDevices()) {
        if (d.id != muse::midi::NONE_DEVICE_ID) {
            result.push_back(d);
        }
    }
    return result;
}

muse::async::Notification MidiInputDevices::devicesChanged() const
{
    return m_devicesChanged;
}

MidiInputDevice MidiInputDevices::currentDevice() const
{
    if (!midiInPort() || !midiInPort()->isConnected()) {
        return {};
    }
    const std::string id = midiInPort()->deviceID();
    for (const MidiInputDevice& d : devices()) {
        if (d.id == id) {
            return d;
        }
    }
    return {};
}

void MidiInputDevices::setCurrentDevice(const std::string& name)
{
    muse::settings()->setSharedValue(INPUT_DEVICE_NAME, muse::Val(name));
    connectPreferred();
}

muse::async::Notification MidiInputDevices::currentDeviceChanged() const
{
    return m_currentDeviceChanged;
}

muse::async::Channel<int, int> MidiInputDevices::noteOn() const
{
    return m_noteOn;
}

muse::async::Channel<MidiInputEvent> MidiInputDevices::events() const
{
    return m_events;
}

std::string MidiInputDevices::rememberedName() const
{
    return muse::settings()->value(INPUT_DEVICE_NAME).toString();
}

void MidiInputDevices::connectPreferred()
{
    if (!midiInPort()) {
        return;
    }
    const std::vector<MidiInputDevice> all = allDevices();
    const int index = chooseMidiInputDevice(all, rememberedName(), muse::midi::NONE_DEVICE_ID);
    if (index < 0) {
        if (midiInPort()->isConnected()) {
            midiInPort()->disconnect();
        }
        return;
    }
    const std::string& id = all[static_cast<size_t>(index)].id;
    if (midiInPort()->isConnected() && midiInPort()->deviceID() == id) {
        return;
    }
    if (const muse::Ret ret = midiInPort()->connect(id); !ret) {
        LOGW() << "Couldn't connect MIDI input " << all[static_cast<size_t>(index)].name << ": " << ret.toString();
    }
}
