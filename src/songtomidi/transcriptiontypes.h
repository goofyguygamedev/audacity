/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI (ADR-0029): what to listen for and the notes that were heard
*/
#pragma once

#include <functional>
#include <vector>

namespace au::songtomidi {
//! What the audio holds. One part at a time: there is no separation of a full mix (yet)
enum class Part {
    Melody = 0, //!< one note at a time
    Bass,       //!< one low note at a time
    Chords,     //!< several notes at once
    Drums,      //!< kick, snare and hi-hat hits
};

enum class Timing {
    AudioBeat = 0, //!< sixteenth notes of the audio's own tempo
    ProjectBeat,   //!< sixteenth notes of the project
    AsPlayed,      //!< where each note was heard
};

struct TranscribeSettings {
    Part part = Part::Melody;
    Timing timing = Timing::AudioBeat;
    double tempo = 0.0;         //!< AudioBeat: the audio's tempo in quarter notes per minute; 0 = detect
    double projectTempo = 120.0; //!< ProjectBeat
    double projectOffset = 0.0;  //!< ProjectBeat: seconds from the start of the audio to a project beat
    double sensitivity = 0.5;   //!< 0..1: higher finds more (and more wrong) notes
    int threads = 4;            //!< kept low on purpose: this runs while the user works
};

struct HeardNote {
    double start = 0.0;    //!< seconds from the start of the audio
    double duration = 0.0;
    int pitch = 60;
    int velocity = 100;
};

struct Transcription {
    std::vector<HeardNote> notes; //!< sorted by start, no two of one pitch overlap
    double tempo = 0.0;           //!< the tempo the notes were put on; 0 = as played
    bool clearBeat = false;       //!< AudioBeat: a tempo was given or found; false = notes left as played
    bool cancelled = false;
};

//! 0..1; return false to stop. Called from a worker thread
using TranscribeProgress = std::function<bool (double)>;
}
