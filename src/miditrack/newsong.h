/*
* Audacity: A Digital Audio Editor
*
* daw/main: a whole arrangement of MIDI tracks made of preset patterns, built in one go
* (IMidiTrackNotes::buildSong; used by the random song generator, see the songgen module)
*/
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "miditracktypes.h"

namespace au::miditrack {
//! One loop box: a pattern file repeated over `bars` bars from `startBar` (bars from the song's start)
struct NewSongClip {
    std::string path;           //!< the pattern's .mid file
    std::string name;           //!< the loop box's name (its right-click menu)
    int startBar = 0;
    int bars = 1;               //!< length of the box
    int loopBars = 1;           //!< length of the loop; notes of the file starting at or past it are left out
    int transpose = 0;          //!< semitones (0 for drums)
    double velocityScale = 1.0; //!< 1 = as written
    double fadeInBars = 0.0;
    double fadeOutBars = 0.0;
};

struct NewSongTrack {
    std::string name;
    MidiTrackSoundInfo sound;
    double volumeDb = 0.0;
    double pan = 0.0;           //!< -1..1
    std::vector<NewSongClip> clips;
    //! Notes and boxes that don't come from pattern files, next to the clips: in project seconds, used as they are
    MidiNotes notes;
    std::vector<MidiRegion> regions;
};

struct NewSong {
    bool setTempo = false;      //!< set the project's tempo and time signature first (MIDI tracks follow it)
    double tempo = 120.0;
    int beatsPerBar = 4;
    int beatUnit = 4;
    bool setKey = false;        //!< set the project key first (tracks that follow it move along)
    int keyTonic = 0;           //!< 0..11
    bool keyMinor = false;
    double startTime = 0.0;     //!< seconds; bar 0 of the song (put it on a bar line)
    double humanize = 0.0;      //!< 0..1: random velocity changes, up to ±12 at 1
    uint64_t seed = 0;          //!< for humanize
    std::vector<NewSongTrack> tracks;
};

//! A loop box's notes over its whole length: the loop's notes (starting before loopBars) repeated,
//! the last copy cut at the end, velocities scaled. Times from 0 (the box's start).
//! `pattern` is the file's notes from 0; `barSeconds` the length of one bar.
inline MidiNotes repeatClipNotes(const MidiNotes& pattern, const NewSongClip& clip, double barSeconds)
{
    constexpr double EPS = 1e-6;
    const double loop = std::max(1, clip.loopBars) * barSeconds;
    const double length = std::max(1, clip.bars) * barSeconds;
    MidiNotes result;
    for (int k = 0; k * loop < length - EPS; ++k) {
        for (MidiNote n : pattern) {
            if (n.startTime >= loop - EPS) {
                continue;
            }
            n.startTime += k * loop;
            if (n.startTime >= length - EPS) {
                continue;
            }
            n.duration = std::min(n.duration, length - n.startTime);
            n.velocity = std::clamp(static_cast<int>(std::lround(n.velocity * clip.velocityScale)), 1, 127);
            result.push_back(n);
        }
    }
    return result;
}

//! Notes of one pitch must not overlap: a note-off of the earlier one would cut the later one short.
//! Each note ends (a hair) before the next one of its pitch starts; notes left with no length are dropped.
inline MidiNotes untangleSamePitch(MidiNotes notes)
{
    constexpr double GAP = 0.002;
    std::stable_sort(notes.begin(), notes.end(), [](const MidiNote& a, const MidiNote& b) {
        return a.pitch != b.pitch ? a.pitch < b.pitch : a.startTime < b.startTime;
    });
    MidiNotes result;
    result.reserve(notes.size());
    for (size_t i = 0; i < notes.size(); ++i) {
        MidiNote n = notes[i];
        if (i + 1 < notes.size() && notes[i + 1].pitch == n.pitch) {
            const double room = notes[i + 1].startTime - n.startTime;
            if (room < GAP) {
                // Same start: keep the louder one (it comes second only if it is louder)
                if (notes[i + 1].velocity < n.velocity) {
                    notes[i + 1].velocity = n.velocity;
                }
                notes[i + 1].duration = std::max(notes[i + 1].duration, n.duration);
                continue;
            }
            n.duration = std::min(n.duration, room - GAP);
        }
        if (n.duration > 0.0) {
            result.push_back(n);
        }
    }
    std::stable_sort(result.begin(), result.end(), [](const MidiNote& a, const MidiNote& b) {
        return a.startTime != b.startTime ? a.startTime < b.startTime : a.pitch < b.pitch;
    });
    return result;
}
}
