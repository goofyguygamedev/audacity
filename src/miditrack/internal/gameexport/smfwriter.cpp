/*
* Audacity: A Digital Audio Editor
*
* daw/main: see smfwriter.h
*/
#include "smfwriter.h"

#include <algorithm>
#include <cmath>

using namespace au::miditrack::gameexport;

namespace {
uint8_t clamp7(int v)
{
    return static_cast<uint8_t>(std::clamp(v, 0, 127));
}

uint8_t channelNibble(int channel)
{
    return static_cast<uint8_t>(std::clamp(channel, 0, 15));
}

void putVarLen(std::vector<uint8_t>& out, uint32_t value)
{
    uint8_t buffer[5];
    int n = 0;
    buffer[n++] = static_cast<uint8_t>(value & 0x7F);
    while ((value >>= 7) != 0) {
        buffer[n++] = static_cast<uint8_t>(0x80 | (value & 0x7F));
    }
    while (n > 0) {
        out.push_back(buffer[--n]);
    }
}

void putBE(std::vector<uint8_t>& out, uint32_t value, int bytes)
{
    for (int i = bytes - 1; i >= 0; --i) {
        out.push_back(static_cast<uint8_t>((value >> (8 * i)) & 0xFF));
    }
}
}

void SmfTrack::meta(uint32_t tick, uint8_t type, const std::vector<uint8_t>& data)
{
    SmfEvent e;
    e.tick = tick;
    e.order = ORDER_META;
    e.bytes = { 0xFF, type };
    putVarLen(e.bytes, static_cast<uint32_t>(data.size()));
    e.bytes.insert(e.bytes.end(), data.begin(), data.end());
    m_events.push_back(std::move(e));
}

void SmfTrack::text(uint32_t tick, uint8_t type, const std::string& text)
{
    meta(tick, type, std::vector<uint8_t>(text.begin(), text.end()));
}

void SmfTrack::tempo(uint32_t tick, double bpm)
{
    const double safeBpm = bpm > 0.0 ? bpm : 120.0;
    const auto usPerQuarter = static_cast<uint32_t>(std::clamp(std::lround(60000000.0 / safeBpm), 1L, 0xFFFFFFL));
    meta(tick, 0x51, { static_cast<uint8_t>(usPerQuarter >> 16), static_cast<uint8_t>(usPerQuarter >> 8),
                       static_cast<uint8_t>(usPerQuarter) });
}

void SmfTrack::timeSignature(uint32_t tick, int numerator, int denominator)
{
    int power = 0;
    while ((1 << power) < denominator && power < 7) {
        ++power;
    }
    // 24 MIDI clocks per metronome click, 8 32nd notes per quarter
    meta(tick, 0x58, { static_cast<uint8_t>(std::clamp(numerator, 1, 255)), static_cast<uint8_t>(power), 24, 8 });
}

void SmfTrack::keySignature(uint32_t tick, int sharps, bool minor)
{
    meta(tick, 0x59, { static_cast<uint8_t>(static_cast<int8_t>(std::clamp(sharps, -7, 7))), static_cast<uint8_t>(minor ? 1 : 0) });
}

void SmfTrack::controlChange(uint32_t tick, int channel, int controller, int value, int order)
{
    m_events.push_back({ tick, order, { static_cast<uint8_t>(0xB0 | channelNibble(channel)), clamp7(controller), clamp7(value) } });
}

void SmfTrack::programChange(uint32_t tick, int channel, int program)
{
    m_events.push_back({ tick, ORDER_SETUP, { static_cast<uint8_t>(0xC0 | channelNibble(channel)), clamp7(program) } });
}

void SmfTrack::noteOn(uint32_t tick, int channel, int pitch, int velocity)
{
    m_events.push_back({ tick, ORDER_NOTE_ON, { static_cast<uint8_t>(0x90 | channelNibble(channel)), clamp7(pitch),
                                                static_cast<uint8_t>(std::clamp(velocity, 1, 127)) } });
}

void SmfTrack::noteOff(uint32_t tick, int channel, int pitch)
{
    m_events.push_back({ tick, ORDER_NOTE_OFF, { static_cast<uint8_t>(0x80 | channelNibble(channel)), clamp7(pitch), 64 } });
}

std::vector<uint8_t> au::miditrack::gameexport::writeSmf(const std::vector<SmfTrack>& tracks, int ticksPerQuarter)
{
    std::vector<uint8_t> out;
    out.insert(out.end(), { 'M', 'T', 'h', 'd' });
    putBE(out, 6, 4);
    putBE(out, tracks.size() == 1 ? 0 : 1, 2);
    putBE(out, static_cast<uint32_t>(tracks.size()), 2);
    putBE(out, static_cast<uint32_t>(std::clamp(ticksPerQuarter, 1, 0x7FFF)), 2);

    for (const SmfTrack& track : tracks) {
        std::vector<SmfEvent> events = track.events();
        std::stable_sort(events.begin(), events.end(), [](const SmfEvent& a, const SmfEvent& b) {
            return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
        });

        std::vector<uint8_t> data;
        uint32_t last = 0;
        for (const SmfEvent& e : events) {
            putVarLen(data, e.tick - last);
            last = e.tick;
            data.insert(data.end(), e.bytes.begin(), e.bytes.end());
        }
        putVarLen(data, track.endTick() > last ? track.endTick() - last : 0);
        data.insert(data.end(), { 0xFF, 0x2F, 0x00 }); // end of track

        out.insert(out.end(), { 'M', 'T', 'r', 'k' });
        putBE(out, static_cast<uint32_t>(data.size()), 4);
        out.insert(out.end(), data.begin(), data.end());
    }
    return out;
}

int au::miditrack::gameexport::keySignatureSharps(int tonic, bool minor)
{
    // Major keys by tonic, preferring the spelling with fewer accidentals (F# over Gb, Db over C#)
    static const int majorSharps[12] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
    if (tonic < 0 || tonic > 11) {
        return 0;
    }
    // A minor key has the signature of its relative major, three semitones up
    return majorSharps[minor ? (tonic + 3) % 12 : tonic];
}
