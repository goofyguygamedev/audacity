/*
* Audacity: A Digital Audio Editor
*
* daw/main: per-track input sources (microphone / desktop audio) and record arm.
* Design: .ai/notes/track-types.md (local), phase A.
*/
#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace au::record {
//! What a track records from
enum class TrackInputKind {
    Default = 0,    //!< the input device from audio setup (upstream behaviour)
    Microphone = 1, //!< a real capture device; auto = the system default input
    Desktop = 2,    //!< system audio (WASAPI loopback); auto = loopback of the output device
};

struct TrackInput {
    TrackInputKind kind = TrackInputKind::Default;
    //! The chosen device as listed by IAudioDriverController::inputDevices(); empty = automatic
    std::string device;

    bool operator==(const TrackInput& o) const { return kind == o.kind && device == o.device; }
    bool operator!=(const TrackInput& o) const { return !(*this == o); }
};

//! PortAudio's WASAPI host lists system-audio capture as "<output device> (loopback)"
inline bool isLoopbackDevice(const std::string& device)
{
    std::string lower(device);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return lower.find("(loopback)") != std::string::npos;
}

//! The devices that make sense for a kind: loopbacks for Desktop, everything else for Microphone
inline std::vector<std::string> devicesForKind(TrackInputKind kind, const std::vector<std::string>& devices)
{
    if (kind == TrackInputKind::Default) {
        return devices;
    }
    std::vector<std::string> result;
    for (const auto& d : devices) {
        if (isLoopbackDevice(d) == (kind == TrackInputKind::Desktop)) {
            result.push_back(d);
        }
    }
    return result;
}

//! The concrete device a track input records from, or "" when nothing suitable is connected.
//! Microphone: the chosen device, else the system default input, else the first microphone.
//! Desktop: the chosen device, else the loopback of the output device, else the first loopback.
//! A chosen device that's no longer connected falls back to automatic.
inline std::string resolveInputDevice(const TrackInput& input, const std::vector<std::string>& devices,
                                      const std::string& systemDefaultInput, const std::string& outputDevice)
{
    const auto candidates = devicesForKind(input.kind, devices);
    if (candidates.empty()) {
        return {};
    }
    auto has = [&](const std::string& d) {
        return !d.empty() && std::find(candidates.begin(), candidates.end(), d) != candidates.end();
    };
    if (has(input.device)) {
        return input.device;
    }
    if (input.kind == TrackInputKind::Desktop) {
        for (const auto& d : candidates) {
            if (!outputDevice.empty() && d.rfind(outputDevice, 0) == 0) { // "<output> (loopback)"
                return d;
            }
        }
        return candidates.front();
    }
    if (has(systemDefaultInput)) {
        return systemDefaultInput;
    }
    return candidates.front();
}
}
