/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator: turns options and a seed into a song plan, using the tagged pattern
* library. Pure (no project, no files): the same library, options and seed always give the same plan.
*/
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "miditrack/midilibrarytypes.h"

#include "songgentypes.h"

namespace au::songgen {
//! splitmix64: the same numbers for the same seed on every platform and compiler
class SongRandom
{
public:
    explicit SongRandom(uint64_t seed)
        : m_state(seed * 0x9E3779B97F4A7C15ull + 0xD1B54A32D192ED03ull) {}

    uint64_t next()
    {
        uint64_t z = (m_state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    //! 0 .. n-1 (0 when n is 0)
    size_t below(size_t n) { return n == 0 ? 0 : static_cast<size_t>(next() % n); }
    //! [a, b)
    double real(double a, double b) { return a + (b - a) * static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
    bool chance(double p) { return real(0.0, 1.0) < p; }
    int range(int lo, int hi) { return lo + static_cast<int>(below(static_cast<size_t>(std::max(0, hi - lo) + 1))); }

private:
    uint64_t m_state = 0;
};

//! Names a preset of the SoundFont the song will play; empty = use the General MIDI name
using InstrumentNamer = std::function<std::string (int bank, int program)>;

//! Genres in the library that can make a song (enough patterns, something to harmonize), sorted
std::vector<std::string> songGenres(const std::vector<miditrack::MidiPattern>& library);

//! "True random song": every option picked from the seed (the project fields are left as they are)
SongOptions randomOptions(uint64_t seed, const std::vector<std::string>& genres);

//! The plan: ok = false with an error when no song can be made from the library and options
SongPlan planSong(const std::vector<miditrack::MidiPattern>& library, const SongOptions& options, const InstrumentNamer& namer = {});

//! A seed from a clock or the like, never 0
uint64_t mixSeed(uint64_t value);

// For tests and the UI
//! How many bars a pattern loops: its length, except that a last bar holding only a ringing tail
//! (5, 9, 13 or 17 bars) doesn't count
int loopBarsFor(const miditrack::MidiPattern& pattern);
//! The progression a generated pattern was built on: its first two name words ("lagos sun"); "" if none
std::string patternFamily(const miditrack::MidiPattern& pattern);
std::string generalMidiName(int bank, int program);
}
