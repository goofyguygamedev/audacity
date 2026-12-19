/*
* Audacity: A Digital Audio Editor
*
* daw/main: a minimal Standard MIDI File (format 1) writer for the game-engine music export.
* Pure C++: no Qt, no AU3.
*/
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace au::miditrack::gameexport {
struct SmfEvent {
    uint32_t tick = 0;
    //! Sort key among events at the same tick: lower first (meta/setup < note-off < note-on)
    int order = 0;
    //! Status byte and data (channel messages) or 0xFF, type, data (meta events; length is added)
    std::vector<uint8_t> bytes;
};

class SmfTrack
{
public:
    // Ordering of events that share a tick
    static constexpr int ORDER_META = 0;
    static constexpr int ORDER_SETUP = 1;
    static constexpr int ORDER_CONTROL = 2;
    static constexpr int ORDER_NOTE_OFF = 3;
    static constexpr int ORDER_NOTE_ON = 4;
    //! daw/main: instrument switches between the notes of one tick (baked effects): a switch at
    //! ORDER_NOTE_SWITCH + 2k, the notes it is for at ORDER_NOTE_SWITCH + 2k + 1
    static constexpr int ORDER_NOTE_SWITCH = 5;

    void meta(uint32_t tick, uint8_t type, const std::vector<uint8_t>& data);
    void text(uint32_t tick, uint8_t type, const std::string& text);
    void tempo(uint32_t tick, double bpm);
    void timeSignature(uint32_t tick, int numerator, int denominator);
    //! `sharps` is -7 (7 flats) .. 7 (7 sharps)
    void keySignature(uint32_t tick, int sharps, bool minor);

    void controlChange(uint32_t tick, int channel, int controller, int value, int order = ORDER_CONTROL);
    void programChange(uint32_t tick, int channel, int program, int order = ORDER_SETUP);
    void noteOn(uint32_t tick, int channel, int pitch, int velocity, int order = ORDER_NOTE_ON);
    void noteOff(uint32_t tick, int channel, int pitch);

    //! The end-of-track event is at least at this tick (sets the song length, e.g. for looping)
    void endAt(uint32_t tick) { m_endTick = tick; }
    uint32_t endTick() const { return m_endTick; }

    const std::vector<SmfEvent>& events() const { return m_events; }

private:
    std::vector<SmfEvent> m_events;
    uint32_t m_endTick = 0;
};

//! The bytes of a format-1 file (format 0 when there's a single track)
std::vector<uint8_t> writeSmf(const std::vector<SmfTrack>& tracks, int ticksPerQuarter);

//! Number of sharps (positive) or flats (negative) of a key, for the key signature meta event.
//! `tonic` is a pitch class (0 = C .. 11 = B)
int keySignatureSharps(int tonic, bool minor);
}
