/*
* Audacity: A Digital Audio Editor
*
* daw/main: which MIDI track the keyboard plays live.
*/
#include <gtest/gtest.h>

#include <set>

#include "miditrack/miditracktypes.h"

using namespace au::miditrack;
using au::trackedit::INVALID_TRACK;

namespace {
const std::set<au::trackedit::TrackId> MIDI_TRACKS { 3, 5 };
bool isMidi(au::trackedit::TrackId id)
{
    return MIDI_TRACKS.count(id) > 0;
}
}

TEST(MidiLiveMonitor, FocusedMidiTrackWins)
{
    EXPECT_EQ(chooseMonitoredTrack(5, { 3 }, isMidi), 5);
}

TEST(MidiLiveMonitor, FallsBackToFirstSelectedMidiTrack)
{
    EXPECT_EQ(chooseMonitoredTrack(1, { 2, 3, 5 }, isMidi), 3);
    EXPECT_EQ(chooseMonitoredTrack(INVALID_TRACK, { 5 }, isMidi), 5);
}

TEST(MidiLiveMonitor, NothingWhenNoMidiTrackIsHighlighted)
{
    EXPECT_EQ(chooseMonitoredTrack(1, { 2 }, isMidi), INVALID_TRACK);
    EXPECT_EQ(chooseMonitoredTrack(INVALID_TRACK, {}, isMidi), INVALID_TRACK);
}

TEST(MidiLiveMonitor, ArmedMidiTrackWhenNothingIsHighlighted)
{
    EXPECT_EQ(chooseMonitoredTrack(1, { 2 }, isMidi, { 5 }), 5);
    EXPECT_EQ(chooseMonitoredTrack(3, {}, isMidi, { 5 }), 3); // highlighted wins
}
