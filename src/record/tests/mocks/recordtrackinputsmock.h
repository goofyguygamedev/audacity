/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#pragma once

#include <gmock/gmock.h>

#include "record/irecordtrackinputs.h"

namespace au::record {
class RecordTrackInputsMock : public IRecordTrackInputs
{
public:
    MOCK_METHOD(TrackInput, trackInput, (trackedit::TrackId), (const, override));
    MOCK_METHOD(void, setTrackInput, (trackedit::TrackId, const TrackInput&), (override));
    MOCK_METHOD(bool, isArmed, (trackedit::TrackId), (const, override));
    MOCK_METHOD(void, setArmed, (trackedit::TrackId, bool), (override));
    MOCK_METHOD(std::vector<trackedit::TrackId>, armedTracks, (), (const, override));
    MOCK_METHOD(std::vector<trackedit::TrackId>, armedNonAudioTracks, (), (const, override));
    MOCK_METHOD(muse::async::Channel<trackedit::TrackId>, trackInputChanged, (), (const, override));
    MOCK_METHOD(std::vector<std::string>, availableDevices, (TrackInputKind), (const, override));
    MOCK_METHOD(std::string, resolvedDevice, (const TrackInput&), (const, override));
    MOCK_METHOD(muse::async::Notification, devicesChanged, (), (const, override));
};
}
