/*
* Audacity: A Digital Audio Editor
*
* daw/main: tests for choosing the MIDI input device.
*/
#include <gtest/gtest.h>

#include "miditrack/midiinputtypes.h"

using namespace au::miditrack;

namespace {
const std::string NONE = "-1";
const std::vector<MidiInputDevice> DEVICES {
    { NONE, "No device" },
    { "0:1:2", "Keystation 49" },
    { "1:3:4", "Launchkey Mini" },
};
}

TEST(MidiInput, PicksRememberedDeviceByName)
{
    EXPECT_EQ(chooseMidiInputDevice(DEVICES, "Launchkey Mini", NONE), 2);
}

TEST(MidiInput, FallsBackToFirstRealDevice)
{
    EXPECT_EQ(chooseMidiInputDevice(DEVICES, "", NONE), 1);
    EXPECT_EQ(chooseMidiInputDevice(DEVICES, "Unplugged keyboard", NONE), 1);
}

TEST(MidiInput, NeverPicksThePlaceholder)
{
    EXPECT_EQ(chooseMidiInputDevice({ { NONE, "No device" } }, "No device", NONE), -1);
    EXPECT_EQ(chooseMidiInputDevice({}, "", NONE), -1);
}
