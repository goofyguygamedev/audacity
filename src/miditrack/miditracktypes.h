/*
* Audacity: A Digital Audio Editor
*
* daw/main: plain MIDI note data shared with the UI (no portsmf types leak out of miditrack).
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "trackedit/trackedittypes.h"
#include "au3-clip-processing/FadeSpline.h"

namespace au::miditrack {
struct MidiNote {
    double startTime = 0.0; //!< seconds on the project timeline
    double duration = 0.0;  //!< seconds
    int pitch = 60;         //!< MIDI note number 0..127
    int velocity = 100;     //!< 1..127
};

using MidiNotes = std::vector<MidiNote>;

//! What a MIDI track sounds like
struct MidiTrackSoundInfo {
    std::string soundFont; //!< empty = the default SoundFont; else a library file name or an absolute path
    int bank = 0;          //!< 128 = drum kits
    int program = 0;
    bool chosen = false;   //!< picked by the user: adding a pattern keeps it (see MidiTrackSound::chosen)

    //! Same sound (the `chosen` mark aside)
    bool operator==(const MidiTrackSoundInfo& o) const { return soundFont == o.soundFont && bank == o.bank && program == o.program; }
    //! Untouched: the default SoundFont's first preset, never picked by the user
    bool isUntouchedDefault() const { return !chosen && soundFont.empty() && bank == 0 && program == 0; }
};

//! daw/main: whether adding a pattern gives the track the sound that suits the pattern (the one its
//! preview plays). Yes when no sound was picked by the user (no instrument, SoundFont or sampled
//! instrument) and the track is still the untouched default, or empty (its patterns were all deleted).
//! A track that already plays patterns with a sound it got this way keeps it, so they don't change.
inline bool takesPatternSound(const MidiTrackSoundInfo& sound, bool playsSample, bool hasNotes)
{
    if (sound.chosen || !sound.soundFont.empty() || playsSample) {
        return false;
    }
    return sound.isUntouchedDefault() || !hasNotes;
}

//! Which MIDI track the keyboard plays live: the focused track if it is a MIDI track, otherwise the
//! first selected MIDI track, otherwise the first armed MIDI track; INVALID_TRACK when there is none
inline trackedit::TrackId chooseMonitoredTrack(trackedit::TrackId focused, const std::vector<trackedit::TrackId>& selected,
                                               const std::function<bool(trackedit::TrackId)>& isMidiTrack,
                                               const std::vector<trackedit::TrackId>& armedMidi = {})
{
    if (focused != trackedit::INVALID_TRACK && isMidiTrack(focused)) {
        return focused;
    }
    for (const trackedit::TrackId id : selected) {
        if (isMidiTrack(id)) {
            return id;
        }
    }
    return armedMidi.empty() ? trackedit::INVALID_TRACK : armedMidi.front();
}

//! A loop box on a MIDI track: notes in [start, start + loopLength) repeat until `end`.
//! Times are project seconds; the length is a whole number of bars when created.
//! daw/main: an effect curve spanning a box (see the effectcurves module)
struct MidiRegionEffectCurve {
    uint64_t id = 0;               //!< the curve id of the track effect it drives
    std::vector<double> points;    //!< amounts 0..1, evenly spaced from the box start to its end
    bool operator==(const MidiRegionEffectCurve& o) const { return id == o.id && points == o.points; }
};

struct MidiRegion {
    double start = 0.0;
    double end = 0.0;
    double loopLength = 0.0;
    double fadeIn = 0.0;               //!< seconds from the start
    double fadeOut = 0.0;              //!< seconds before the end
    std::vector<double> fadeInCurve;   //!< spline points, 0 (silent end) .. 1; empty = linear
    std::vector<double> fadeOutCurve;
    std::string name;                  //!< what made the box: the pattern, the MIDI file or "Recording"
    std::vector<MidiRegionEffectCurve> effectCurves; //!< daw/main: effect curves spanning the box

    int repeats() const { return loopLength > 0.0 ? std::max(1, static_cast<int>(std::lround((end - start) / loopLength))) : 1; }
    bool operator==(const MidiRegion& o) const
    {
        return start == o.start && end == o.end && loopLength == o.loopLength && fadeIn == o.fadeIn && fadeOut == o.fadeOut
               && fadeInCurve == o.fadeInCurve && fadeOutCurve == o.fadeOutCurve && effectCurves == o.effectCurves;
    }
};
using MidiRegions = std::vector<MidiRegion>;

//! The beat grid of the project
struct BeatGrid {
    double tempo = 120.0;  //!< quarter notes per minute
    int beatsPerBar = 4;
    int beatUnit = 4;

    double beatSeconds() const { return 60.0 / std::max(1.0, tempo) * 4.0 / std::max(1, beatUnit); }
    double barSeconds() const { return beatSeconds() * std::max(1, beatsPerBar); }
};

inline double snapToGrid(double t, double step)
{
    return step > 0.0 ? std::round(t / step) * step : t;
}

inline double snapDown(double t, double step)
{
    return step > 0.0 ? std::floor(t / step + 1e-9) * step : t;
}

//! A length rounded up to whole bars (at least one)
inline double wholeBars(double seconds, const BeatGrid& grid)
{
    const double bar = grid.barSeconds();
    return std::max(1.0, std::ceil(seconds / bar - 1e-6)) * bar;
}

//! How many times the loop repeats when its handle is dragged to `dragTime`
inline int repeatsForDrag(const MidiRegion& region, double dragTime)
{
    if (region.loopLength <= 0.0) {
        return 1;
    }
    return std::max(1, static_cast<int>(std::lround((dragTime - region.start) / region.loopLength)));
}

//! Move a loop box's end. Notes already in the kept part stay as they are (including edits in
//! later repetitions); the part past the old end is filled with copies of the first loop (the last
//! copy may be partial, and notes are cut at the new end); a shorter box drops the notes that start
//! after the new end. Notes outside the box are untouched.
inline MidiNotes setRegionEnd(const MidiNotes& notes, MidiRegion& region, double newEnd)
{
    constexpr double EPS = 1e-6;
    newEnd = std::max(newEnd, region.start + EPS * 10);
    const double oldEnd = region.end;

    MidiNotes result;
    MidiNotes firstLoop;
    for (const MidiNote& n : notes) {
        const bool inRegion = n.startTime >= region.start - EPS && n.startTime < oldEnd - EPS;
        if (inRegion && n.startTime < region.start + region.loopLength - EPS) {
            firstLoop.push_back(n);
        }
        if (inRegion && n.startTime >= newEnd - EPS) {
            continue; // cut off by shrinking
        }
        result.push_back(n);
    }
    if (newEnd > oldEnd + EPS && region.loopLength > 0.0) {
        for (int k = 1; region.start + k * region.loopLength < newEnd - EPS; ++k) {
            for (MidiNote n : firstLoop) {
                n.startTime += k * region.loopLength;
                if (n.startTime < oldEnd - EPS || n.startTime >= newEnd - EPS) {
                    continue; // already there, or past the new end
                }
                n.duration = std::min(n.duration, newEnd - n.startTime);
                result.push_back(n);
            }
        }
    }
    std::sort(result.begin(), result.end(), [](const MidiNote& a, const MidiNote& b) {
        return a.startTime != b.startTime ? a.startTime < b.startTime : a.pitch < b.pitch;
    });
    region.end = newEnd;
    return result;
}

//! Repeat a loop a whole number of times
inline MidiNotes setRegionRepeats(const MidiNotes& notes, MidiRegion& region, int repeats)
{
    return setRegionEnd(notes, region, region.start + std::max(1, repeats) * region.loopLength);
}

//! The pitch rows a MIDI track shows: everything (fit) or a range the user scrolled/zoomed to
struct PitchView {
    int low = 48;
    int high = 72;
    bool fitAll = true;

    int rows() const { return high - low + 1; }
};

constexpr int MIN_PITCH_ROWS = 12;
constexpr int MAX_PITCH = 127;

//! The range that shows all notes, at least two octaves, centred on them
inline PitchView fitPitchView(const MidiNotes& notes)
{
    PitchView v;
    v.fitAll = true;
    if (notes.empty()) {
        v.low = 48;
        v.high = 72;
        return v;
    }
    auto [lo, hi] = std::minmax_element(notes.begin(), notes.end(), [](const MidiNote& a, const MidiNote& b) { return a.pitch < b.pitch; });
    v.low = lo->pitch;
    v.high = hi->pitch;
    constexpr int MIN_FIT_SPAN = 24;
    const int missing = MIN_FIT_SPAN - (v.high - v.low);
    if (missing > 0) {
        v.low = std::max(0, v.low - missing / 2);
        v.high = std::min(MAX_PITCH, v.low + MIN_FIT_SPAN);
        v.low = std::max(0, v.high - MIN_FIT_SPAN);
    }
    return v;
}

//! Scroll by semitones (positive = up), keeping the span and staying inside 0..127
inline PitchView scrollPitchView(PitchView v, int semitones)
{
    const int span = v.high - v.low;
    v.low = std::clamp(v.low + semitones, 0, MAX_PITCH - span);
    v.high = v.low + span;
    v.fitAll = false;
    return v;
}

//! Zoom around a pitch: factor < 1 shows fewer rows (zoom in), > 1 more rows
inline PitchView zoomPitchView(PitchView v, double factor, int aroundPitch)
{
    const int oldRows = v.rows();
    int rows = static_cast<int>(std::lround(oldRows * factor));
    if (rows == oldRows) {
        rows += factor < 1.0 ? -1 : 1;
    }
    rows = std::clamp(rows, MIN_PITCH_ROWS, MAX_PITCH + 1);
    aroundPitch = std::clamp(aroundPitch, v.low, v.high);
    const double frac = oldRows > 1 ? double(aroundPitch - v.low) / (oldRows - 1) : 0.5;
    int low = static_cast<int>(std::lround(aroundPitch - frac * (rows - 1)));
    low = std::clamp(low, 0, MAX_PITCH + 1 - rows);
    v.low = low;
    v.high = low + rows - 1;
    v.fitAll = false;
    return v;
}

//! Per-track locks against following the project key / tempo
struct TrackLocks {
    bool key = false;
    bool tempo = false;
    bool operator==(const TrackLocks& o) const { return key == o.key && tempo == o.tempo; }
};

//! A track's own key and tempo; unset (-1 / 0) means the project's
struct TrackMusic {
    int tonic = -1;
    bool minor = false;
    double tempo = 0.0;
};

//! Shift a key's tonic by semitones (an unset key stays unset)
inline int shiftTonic(int tonic, int semitones)
{
    return tonic < 0 ? tonic : ((tonic + semitones) % 12 + 12) % 12;
}

//! Semitones a track moves when the project key changes from one tonic to another (0..11):
//! the smallest move, -5..+6. 0 when either key is unset (tonic < 0).
inline int keyChangeSemitones(int oldTonic, int newTonic)
{
    if (oldTonic < 0 || newTonic < 0) {
        return 0;
    }
    int d = ((newTonic - oldTonic) % 12 + 12) % 12;
    return d > 6 ? d - 12 : d;
}

//! Pitch class of a key's relative major: C major and A minor are 0, D major and B minor 2.
//! No key (tonic < 0) counts as C major, the key the built-in patterns are written in.
inline int keyRelativeMajor(int tonic, bool minor)
{
    if (tonic < 0) {
        return 0;
    }
    return ((minor ? tonic + 3 : tonic) % 12 + 12) % 12;
}

//! Semitones notes move from one key to another, the smallest move (-5..+6). Keys are compared by
//! their relative major, the same way patterns are put into a key (C major / A minor material),
//! so material added before and after a key change stays in one key: C major -> A minor doesn't
//! move, C major -> C minor moves up 3 (to E♭ major, C minor's notes). No key = C major.
inline int keyMoveSemitones(int oldTonic, bool oldMinor, int newTonic, bool newMinor)
{
    int d = ((keyRelativeMajor(newTonic, newMinor) - keyRelativeMajor(oldTonic, oldMinor)) % 12 + 12) % 12;
    return d > 6 ? d - 12 : d;
}

//! Whether every note can move by `semitones` and stay in the MIDI range (0..127)
inline bool canTranspose(const MidiNotes& notes, int semitones)
{
    for (const MidiNote& n : notes) {
        if (n.pitch + semitones < 0 || n.pitch + semitones > MAX_PITCH) {
            return false;
        }
    }
    return true;
}

inline MidiNotes transposeNotes(MidiNotes notes, int semitones)
{
    for (MidiNote& n : notes) {
        n.pitch = std::clamp(n.pitch + semitones, 0, MAX_PITCH);
    }
    return notes;
}

//! Re-time notes and loop boxes for a tempo change: everything keeps its beat position
inline void scaleTiming(MidiNotes& notes, MidiRegions& regions, double oldTempo, double newTempo)
{
    if (!(oldTempo > 0.0) || !(newTempo > 0.0)) {
        return;
    }
    const double f = oldTempo / newTempo;
    for (MidiNote& n : notes) {
        n.startTime *= f;
        n.duration *= f;
    }
    for (MidiRegion& r : regions) {
        r.start *= f;
        r.end *= f;
        r.loopLength *= f;
    }
}

//! Notes that start inside a loop box belong to it
inline bool inRegion(const MidiNote& n, const MidiRegion& r)
{
    constexpr double EPS = 1e-6;
    return n.startTime >= r.start - EPS && n.startTime < r.end - EPS;
}

//! Move a loop box and its notes so it starts at `newStart`
inline MidiNotes moveRegion(MidiNotes notes, MidiRegion& region, double newStart)
{
    newStart = std::max(0.0, newStart);
    const double delta = newStart - region.start;
    for (MidiNote& n : notes) {
        if (inRegion(n, region)) {
            n.startTime += delta;
        }
    }
    region.start += delta;
    region.end += delta;
    std::sort(notes.begin(), notes.end(), [](const MidiNote& a, const MidiNote& b) {
        return a.startTime != b.startTime ? a.startTime < b.startTime : a.pitch < b.pitch;
    });
    return notes;
}

//! Remove a loop box's notes
inline MidiNotes withoutRegionNotes(const MidiNotes& notes, const MidiRegion& region)
{
    MidiNotes result;
    for (const MidiNote& n : notes) {
        if (!inRegion(n, region)) {
            result.push_back(n);
        }
    }
    return result;
}

//! Move a loop box's edges (dragging its left or right side). Notes of the box that start outside
//! the new range are dropped and notes running past the new end are cut there; moving an edge
//! outwards fills the new room with copies of the loop (forwards like setRegionEnd, backwards from
//! the start). A box cut shorter than its loop makes what is left the loop. Fades are kept inside
//! the box. Notes outside the box are untouched.
inline MidiNotes trimRegion(const MidiNotes& notes, MidiRegion& region, double newStart, double newEnd)
{
    constexpr double EPS = 1e-6;
    constexpr double MIN_LENGTH = 1e-3;
    newStart = std::max(0.0, newStart);
    newEnd = std::max(newEnd, newStart + MIN_LENGTH);
    const double oldStart = region.start;
    const double oldEnd = region.end;
    const double loop = region.loopLength > 0.0 ? region.loopLength : oldEnd - oldStart;

    MidiNotes result;
    MidiNotes firstLoop;
    for (const MidiNote& n : notes) {
        if (!inRegion(n, region)) {
            result.push_back(n);
            continue;
        }
        if (n.startTime < oldStart + loop - EPS) {
            firstLoop.push_back(n);
        }
        if (n.startTime < newStart - EPS || n.startTime >= newEnd - EPS) {
            continue; // cut off
        }
        MidiNote kept = n;
        kept.duration = std::min(kept.duration, newEnd - kept.startTime);
        result.push_back(kept);
    }
    if (loop > 0.0) {
        auto fill = [&](double from, double to, int step) {
            for (int k = step; ; k += step) {
                const double shift = k * loop;
                if (step > 0 ? oldStart + shift >= to - EPS : oldStart + shift + loop <= from + EPS) {
                    break;
                }
                for (MidiNote n : firstLoop) {
                    n.startTime += shift;
                    if (n.startTime < from - EPS || n.startTime >= to - EPS) {
                        continue;
                    }
                    n.duration = std::min(n.duration, newEnd - n.startTime);
                    result.push_back(n);
                }
            }
        };
        if (newEnd > oldEnd + EPS) {
            fill(oldEnd, newEnd, 1);
        }
        if (newStart < oldStart - EPS) {
            fill(newStart, oldStart, -1);
        }
    }
    std::sort(result.begin(), result.end(), [](const MidiNote& a, const MidiNote& b) {
        return a.startTime != b.startTime ? a.startTime < b.startTime : a.pitch < b.pitch;
    });

    region.start = newStart;
    region.end = newEnd;
    const double length = newEnd - newStart;
    if (region.loopLength <= 0.0 || length < region.loopLength - EPS) {
        region.loopLength = length;
    }
    region.fadeIn = std::clamp(region.fadeIn, 0.0, length);
    region.fadeOut = std::clamp(region.fadeOut, 0.0, length - region.fadeIn);
    return result;
}

//! Copied notes placed at `at` (their times are offsets from the copy's start). With a loop box,
//! notes that would start past its end are dropped and the rest are cut at its end. Notes that
//! would land exactly on an existing note (same pitch and start) are left out.
inline MidiNotes pastedNotes(const MidiNotes& clipboard, double at, const MidiRegion* box, const MidiNotes& existing)
{
    constexpr double EPS = 1e-6;
    MidiNotes result;
    for (MidiNote n : clipboard) {
        n.startTime = std::max(0.0, at + n.startTime);
        if (box) {
            if (n.startTime < box->start - EPS || n.startTime >= box->end - EPS) {
                continue;
            }
            n.duration = std::min(n.duration, box->end - n.startTime);
        }
        const bool duplicate = std::any_of(existing.begin(), existing.end(), [&](const MidiNote& e) {
            return e.pitch == n.pitch && std::abs(e.startTime - n.startTime) < EPS;
        });
        if (!duplicate && n.duration > EPS) {
            result.push_back(n);
        }
    }
    return result;
}

inline FadeSpline toFadeSpline(const std::vector<double>& points)
{
    FadeSpline spline;
    spline.count = static_cast<int>(std::min<size_t>(points.size(), FadeSpline::maxPoints));
    for (int i = 0; i < spline.count; ++i) {
        spline.y[i] = static_cast<float>(std::clamp(points[i], 0.0, 1.0));
    }
    return spline;
}

//! The curve's points as stored; an empty (linear) curve becomes one point on the line
inline std::vector<double> fadeCurvePoints(const std::vector<double>& stored)
{
    return stored.empty() ? std::vector<double> { 0.5 } : stored;
}

//! The same curve through `count` evenly spaced points (1..16)
inline std::vector<double> resampleFadeCurve(const std::vector<double>& stored, int count)
{
    const FadeSpline spline = toFadeSpline(fadeCurvePoints(stored)).resampled(std::clamp(count, 1, FadeSpline::maxPoints));
    return std::vector<double>(spline.y.begin(), spline.y.begin() + spline.count);
}

//! The loop box's fade gain at time `t` (1 outside its fades)
inline double regionFadeGain(const MidiRegion& r, double t)
{
    double g = 1.0;
    if (r.fadeIn > 0.0 && t >= r.start && t < r.start + r.fadeIn) {
        g *= toFadeSpline(r.fadeInCurve).evaluate((t - r.start) / r.fadeIn);
    }
    if (r.fadeOut > 0.0 && t > r.end - r.fadeOut && t <= r.end) {
        g *= toFadeSpline(r.fadeOutCurve).evaluate((r.end - t) / r.fadeOut);
    }
    return g;
}

//! daw/main: Quantize. The grid is a fraction of a whole note (1/16 = 0.0625; triplets are 2/3 of
//! that); `wholeNoteSeconds` = 240 / tempo. Grid lines start at 0 (bar 1).
struct QuantizeSettings {
    double gridWholeNotes = 1.0 / 16.0;
    bool triplet = false;
    bool lengths = false;   //!< also snap note ends (each note keeps at least one grid step)
    double strength = 1.0;  //!< 0..1: how far notes move towards the grid
};

inline double quantizeStep(const QuantizeSettings& q, double wholeNoteSeconds)
{
    return wholeNoteSeconds * q.gridWholeNotes * (q.triplet ? 2.0 / 3.0 : 1.0);
}

//! Quantize the notes that start in [rangeStart, rangeEnd) (the whole track: -inf..+inf); others
//! are untouched. Quantized notes stay inside the range (a start that would land on its end goes
//! to the grid line before it, ends are cut at it). When two notes of one pitch land on the same
//! start, the louder (then longer) one is kept. Returns the notes sorted.
inline MidiNotes quantizeNotes(const MidiNotes& notes, const QuantizeSettings& q, double wholeNoteSeconds,
                               double rangeStart = -1e300, double rangeEnd = 1e300)
{
    constexpr double EPS = 1e-6;
    const double step = quantizeStep(q, wholeNoteSeconds);
    const double strength = std::clamp(q.strength, 0.0, 1.0);
    if (!(step > 0.0) || strength <= 0.0) {
        return notes;
    }
    const auto toward = [strength](double from, double to) { return from + (to - from) * strength; };

    MidiNotes untouched;
    MidiNotes moved;
    for (const MidiNote& n : notes) {
        if (n.startTime < rangeStart - EPS || n.startTime >= rangeEnd - EPS) {
            untouched.push_back(n);
            continue;
        }
        const double end = n.startTime + n.duration;
        double gridStart = snapToGrid(n.startTime, step);
        if (gridStart < rangeStart - EPS) {
            gridStart += step;
        }
        if (gridStart >= rangeEnd - EPS) {
            gridStart -= step;
        }
        gridStart = std::max(gridStart, rangeStart);
        MidiNote out = n;
        out.startTime = toward(n.startTime, gridStart);
        double newEnd = out.startTime + n.duration;
        if (q.lengths) {
            const double gridEnd = std::max(snapToGrid(end, step), gridStart + step);
            newEnd = std::max(toward(end, gridEnd), out.startTime + EPS);
        }
        newEnd = std::min(newEnd, rangeEnd);
        out.duration = std::max(newEnd - out.startTime, 0.001);
        moved.push_back(out);
    }

    // Same pitch on the same start: keep the louder, then the longer note
    std::sort(moved.begin(), moved.end(), [](const MidiNote& a, const MidiNote& b) {
        if (a.pitch != b.pitch) {
            return a.pitch < b.pitch;
        }
        if (std::abs(a.startTime - b.startTime) > 1e-6) {
            return a.startTime < b.startTime;
        }
        return a.velocity != b.velocity ? a.velocity > b.velocity : a.duration > b.duration;
    });
    MidiNotes result = untouched;
    for (size_t i = 0; i < moved.size(); ++i) {
        if (i > 0 && moved[i].pitch == moved[i - 1].pitch && std::abs(moved[i].startTime - result.back().startTime) <= 1e-6
            && result.back().pitch == moved[i].pitch) {
            continue;
        }
        result.push_back(moved[i]);
    }
    std::sort(result.begin(), result.end(), [](const MidiNote& a, const MidiNote& b) {
        return a.startTime != b.startTime ? a.startTime < b.startTime : a.pitch < b.pitch;
    });
    return result;
}

//! The grids offered in the Quantize menus: note value denominator (4 = quarter) and triplet
struct QuantizeGrid {
    int denominator = 16;
    bool triplet = false;
};

inline const std::vector<QuantizeGrid>& quantizeGrids()
{
    static const std::vector<QuantizeGrid> grids = {
        { 4, false }, { 8, false }, { 16, false }, { 32, false }, { 8, true }, { 16, true },
    };
    return grids;
}

inline QuantizeSettings quantizeSettings(int denominator, bool triplet, bool lengths)
{
    QuantizeSettings q;
    q.gridWholeNotes = 1.0 / std::max(1, denominator);
    q.triplet = triplet;
    q.lengths = lengths;
    return q;
}

//! Quantize one loop box's notes (`regionIndex`), or the whole track (-1): each box's notes stay in
//! their box, notes outside every box snap freely.
inline MidiNotes quantizeTrackNotes(const MidiNotes& notes, const MidiRegions& regions, int regionIndex,
                                    const QuantizeSettings& q, double wholeNoteSeconds)
{
    if (regionIndex >= 0) {
        if (static_cast<size_t>(regionIndex) >= regions.size()) {
            return notes;
        }
        const MidiRegion& r = regions[static_cast<size_t>(regionIndex)];
        return quantizeNotes(notes, q, wholeNoteSeconds, r.start, r.end);
    }
    MidiNotes inBoxes;
    MidiNotes loose;
    for (const MidiNote& n : notes) {
        const bool boxed = std::any_of(regions.begin(), regions.end(), [&n](const MidiRegion& r) { return inRegion(n, r); });
        (boxed ? inBoxes : loose).push_back(n);
    }
    for (const MidiRegion& r : regions) {
        inBoxes = quantizeNotes(inBoxes, q, wholeNoteSeconds, r.start, r.end);
    }
    MidiNotes result = quantizeNotes(loose, q, wholeNoteSeconds);
    result.insert(result.end(), inBoxes.begin(), inBoxes.end());
    std::sort(result.begin(), result.end(), [](const MidiNote& a, const MidiNote& b) {
        return a.startTime != b.startTime ? a.startTime < b.startTime : a.pitch < b.pitch;
    });
    return result;
}

//! Track volume in dB (as the volume slider shows it) and linear gain
inline double dbToGain(double db)
{
    return db <= -60.0 ? 0.0 : std::pow(10.0, db / 20.0);
}

inline double gainToDb(double gain)
{
    return gain <= 0.001 ? -60.0 : 20.0 * std::log10(gain);
}
}
