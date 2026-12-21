/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030): follows the pitch of a hummed or sung tune and turns it
* into note-on/note-off events. Pure C++ (no Qt, no AU3), made for an audio callback: no allocation,
* no locks and no logging after construction.
*
* How: the input is cleaned (DC and rumble removed), resampled to 16 kHz, and every 4 ms the newest
* 20 ms are compared with themselves one period earlier (YIN) to find the pitch and how clear it is.
* A note starts once the pitch has stayed near one semitone for 12 ms; it moves to another note when
* the voice stays away from it (24 ms, or 12 ms for a jump of more than 1.5 semitones), so vibrato
* doesn't trill; it stops after 40 ms without a clear pitch over the gate (consonants don't chop
* notes); a sudden 12 dB rise re-strikes it (the same note sung again).
*/
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace au::voicemidi {
struct VoiceEvent {
    enum class Type {
        NoteOn,
        NoteOff,
    };
    Type type = Type::NoteOn;
    int pitch = 60;
    int velocity = 100; //!< NoteOn: from how loud the note starts
    //! The input frame (of the block given to process) at which it was decided
    size_t frame = 0;
    //! Seconds between when it was sung (or stopped) and `frame`: recognising takes a moment
    double delay = 0.0;
};

struct VoiceTrackerSettings {
    int octaveShift = 0;     //!< -2..+2: added to every note, in octaves
    double gateDb = -45.0;   //!< quieter than this (dBFS, RMS) is silence
    //! 0..1: how fast the voice is followed. 0 = steady (a note needs a steady, clear pitch and
    //! wobbles are ignored), 1 = quick (fast runs and breathy voices; may flicker). 0.5 = default.
    double sensitivity = 0.5;
    //! Key correction: the pitch classes (bit 0 = C .. bit 11 = B) a played note may have; a sung
    //! pitch plays the nearest allowed note. 0xFFF = every note.
    uint16_t allowedNotes = 0xFFF;
    //! The played notes stay in lowNote..highNote; sung pitches outside move by octaves into it
    int lowNote = 0;
    int highNote = 127;
    //! Advanced: a new note starts at least this many seconds after the last one started (the
    //! note playing holds meanwhile); 0 = no limit. "N changes per S seconds" = S / N.
    double minNoteSeconds = 0.0;
};

enum class ScaleKind {
    Major = 0,
    Minor,
    HarmonicMinor,
    MajorPentatonic,
    MinorPentatonic,
    Blues,
    Dorian,
    Mixolydian,
    Chromatic,
};
constexpr int SCALE_KIND_COUNT = 9;

//! The pitch classes of a scale on `tonic` (0 = C), as VoiceTrackerSettings::allowedNotes
uint16_t scaleNotes(int tonic, ScaleKind scale);

//! The note a pitch (after the octave shift) plays: the nearest allowed note in the range (a pitch
//! outside it first moves by octaves into it); `prefer` wins a tie. -1 when no note is allowed.
int correctNote(double pitch, const VoiceTrackerSettings& settings, int prefer = -1);

class VoiceTracker
{
public:
    static constexpr double ANALYSIS_RATE = 16000.0;
    static constexpr int HOP = 64;          //!< 4 ms
    static constexpr int WINDOW = 320;      //!< 20 ms
    static constexpr double MIN_HZ = 65.0;  //!< a low hum (C2)
    static constexpr double MAX_HZ = 1100.0; //!< a whistle (C#6)
    static constexpr int MAX_EVENTS_PER_HOP = 3;

    explicit VoiceTracker(double inputRate);

    //! Takes effect at the next analysis step; a sounding note whose pitch would change is stopped
    void setSettings(const VoiceTrackerSettings& settings);
    const VoiceTrackerSettings& settings() const { return m_settings; }

    //! Feed `frames` mono samples. Writes up to `maxEvents` events to `out` (in order) and returns
    //! how many; events past `maxEvents` are dropped. Give at least MAX_EVENTS_PER_HOP per 4 ms of input.
    size_t process(const float* samples, size_t frames, VoiceEvent* out, size_t maxEvents);

    //! A NoteOff for the sounding note (if any), e.g. when the input stops
    size_t flush(VoiceEvent* out, size_t maxEvents);

    //! The note sounding now (after the octave shift), -1 when none
    int soundingNote() const { return m_sounding; }
    //! The note a pitch (after the octave shift) plays: the nearest allowed note in the range;
    //! `prefer` wins a tie. -1 when no note is allowed.
    int correctedNote(double pitch, int prefer = -1) const;
    //! The last measured level, dBFS (RMS over the analysis window)
    double levelDb() const { return m_levelDb; }
    //! The last clear pitch, as a MIDI note with cents (after the octave shift); 0 when none
    double heardPitch() const { return m_heardPitch; }

private:
    //! How quickly notes start and move, from the sensitivity
    struct Tuning {
        int startFrames = 3;          // 12 ms near one semitone starts a note
        int moveFrames = 6;           // 24 ms away from the note moves it
        int jumpFrames = 3;           // ... 12 ms for a jump of 2 semitones or more
        double moveDeviation = 0.6;   // semitones from the note before it may move
        double startTolerance = 0.45; // semitones from the nearest semitone to count as steady
        double maxAperiodicity = 0.3; // how unclear (breathy) a pitch may be
    };
    static Tuning tuningFor(double sensitivity);

    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;
        double run(double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    //! One analysis step over the newest samples; appends events
    void analyse(VoiceEvent* out, size_t maxEvents, size_t& count);
    //! YIN: the period in analysis samples (with interpolation) and its aperiodicity (0 = clean)
    bool detect(double& periodOut, double& aperiodicityOut);
    void pushEvent(VoiceEvent* out, size_t maxEvents, size_t& count, VoiceEvent::Type type, int pitch, int velocity,
                   double delay = 0.0);
    //! Seconds of analysis behind a decision taken after `frames` analysis frames
    static double framesDelay(int frames);
    int velocityForLevel(double db) const;

    VoiceTrackerSettings m_settings;
    VoiceTrackerSettings m_pending;
    Tuning m_tuning;
    bool m_settingsChanged = false;

    double m_inputRate;
    double m_step;        // input samples per analysis sample
    double m_phase = 0.0; // position of the next analysis sample between the last two inputs
    double m_prevInput = 0.0;
    Biquad m_highPass;
    Biquad m_lowPass1;
    Biquad m_lowPass2;

    static constexpr int BUFFER = 1024; // > WINDOW + longest period
    size_t m_inputFrame = 0; // the input frame being processed (for VoiceEvent::frame)
    std::array<float, BUFFER> m_buffer {};
    size_t m_write = 0;   // total analysis samples written
    int m_sinceHop = 0;

    std::array<double, 260> m_diff {}; // > ANALYSIS_RATE / MIN_HZ

    // Note state
    int m_sounding = -1;      // the note playing (after octave shift and correction)
    int m_note = -1;          // same; kept apart for clarity of the state machine
    int m_candidate = -1;
    int m_candidateFrames = 0;
    int m_unvoicedFrames = 0;
    int m_noteFrames = 0;
    int m_sinceStartFrames = 1 << 20; // analysis frames since the last NoteOn (for minNoteSeconds)
    std::array<double, 3> m_recentPitch {};
    int m_recentCount = 0;
    std::array<double, 10> m_recentLevels {};
    int m_levelIndex = 0;
    double m_levelDb = -120.0;
    double m_heardPitch = 0.0;
};
}
