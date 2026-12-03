/*
* Audacity: A Digital Audio Editor
*
* daw/main: tests for picking a track's input device.
*/
#include <gtest/gtest.h>

#include "record/trackinputtypes.h"

using namespace au::record;

namespace {
const std::vector<std::string> DEVICES {
    "Microphone (USB Audio)",
    "Headset Microphone (Bluetooth)",
    "Speakers (Realtek(R) Audio) (loopback)",
    "Headphones (Bluetooth) (loopback)",
};
}

TEST(TrackInput, LoopbackDetection)
{
    EXPECT_TRUE(isLoopbackDevice("Speakers (Realtek(R) Audio) (loopback)"));
    EXPECT_TRUE(isLoopbackDevice("Speakers (LOOPBACK)"));
    EXPECT_FALSE(isLoopbackDevice("Microphone (USB Audio)"));
}

TEST(TrackInput, DevicesForKind)
{
    EXPECT_EQ(devicesForKind(TrackInputKind::Microphone, DEVICES),
              (std::vector<std::string> { DEVICES[0], DEVICES[1] }));
    EXPECT_EQ(devicesForKind(TrackInputKind::Desktop, DEVICES),
              (std::vector<std::string> { DEVICES[2], DEVICES[3] }));
    EXPECT_EQ(devicesForKind(TrackInputKind::Default, DEVICES), DEVICES);
}

TEST(TrackInput, MicrophoneAutoUsesSystemDefault)
{
    const TrackInput mic { TrackInputKind::Microphone, "" };
    EXPECT_EQ(resolveInputDevice(mic, DEVICES, DEVICES[1], ""), DEVICES[1]);
    // The default being a loopback (or missing) falls back to the first microphone
    EXPECT_EQ(resolveInputDevice(mic, DEVICES, DEVICES[2], ""), DEVICES[0]);
    EXPECT_EQ(resolveInputDevice(mic, DEVICES, "", ""), DEVICES[0]);
}

TEST(TrackInput, DesktopAutoFollowsOutputDevice)
{
    const TrackInput desktop { TrackInputKind::Desktop, "" };
    EXPECT_EQ(resolveInputDevice(desktop, DEVICES, DEVICES[0], "Headphones (Bluetooth)"), DEVICES[3]);
    EXPECT_EQ(resolveInputDevice(desktop, DEVICES, DEVICES[0], "Unknown output"), DEVICES[2]);
}

TEST(TrackInput, ChosenDeviceWinsWhileConnected)
{
    EXPECT_EQ(resolveInputDevice({ TrackInputKind::Microphone, DEVICES[1] }, DEVICES, DEVICES[0], ""), DEVICES[1]);
    // Unplugged, or of the wrong kind: back to automatic
    EXPECT_EQ(resolveInputDevice({ TrackInputKind::Microphone, "Gone" }, DEVICES, DEVICES[0], ""), DEVICES[0]);
    EXPECT_EQ(resolveInputDevice({ TrackInputKind::Microphone, DEVICES[2] }, DEVICES, DEVICES[0], ""), DEVICES[0]);
}

TEST(TrackInput, NothingSuitableConnected)
{
    const std::vector<std::string> micsOnly { DEVICES[0] };
    EXPECT_EQ(resolveInputDevice({ TrackInputKind::Desktop, "" }, micsOnly, DEVICES[0], "Speakers"), "");
    EXPECT_EQ(resolveInputDevice({ TrackInputKind::Microphone, "" }, {}, "", ""), "");
}
