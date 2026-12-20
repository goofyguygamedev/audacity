/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI (ADR-0029): the steady tempo of a piece of audio. Pure C++
*/
#pragma once

#include <cstddef>
#include <vector>

namespace au::songtomidi {
//! Loudness and its jumps every `hopSeconds`, per frequency band: what note and drum attacks look like
struct AttackBands {
    static constexpr int COUNT = 4;

    double hopSeconds = 0.0;
    size_t frames = 0;
    std::vector<float> rise[COUNT];  //!< dB louder than 15 ms earlier, >= 0
    std::vector<float> level[COUNT]; //!< dB
};

AttackBands attackBands(const std::vector<float>& audio, double rate, int threads);

struct Beat {
    double tempo = 0.0;     //!< quarter notes per minute
    double offset = 0.0;    //!< seconds to the first sixteenth note
    int beatStep = 0;       //!< which of the first four sixteenths is on a beat
    double strength = 0.0;  //!< how far the pulse stands out from chance
    bool clear = false;

    double step() const { return tempo > 0.0 ? 15.0 / tempo : 0.0; }
};

//! With `tempo` > 0 only where the beats fall is looked for
Beat findBeat(const AttackBands& bands, double tempo = 0.0);
}
