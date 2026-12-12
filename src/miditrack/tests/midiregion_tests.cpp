/*
* Audacity: A Digital Audio Editor
*
* daw/main: loop boxes, the beat grid and the piano-roll pitch view.
*/
#include <gtest/gtest.h>

#include "miditrack/miditracktypes.h"

using namespace au::miditrack;

namespace {
MidiNote note(double start, int pitch, double dur = 0.25)
{
    MidiNote n;
    n.startTime = start;
    n.duration = dur;
    n.pitch = pitch;
    return n;
}
}

TEST(MidiGrid, BarsAndBeats)
{
    BeatGrid g { 120.0, 4, 4 };
    EXPECT_DOUBLE_EQ(g.beatSeconds(), 0.5);
    EXPECT_DOUBLE_EQ(g.barSeconds(), 2.0);
    EXPECT_DOUBLE_EQ(wholeBars(0.1, g), 2.0);
    EXPECT_DOUBLE_EQ(wholeBars(2.0, g), 2.0);
    EXPECT_DOUBLE_EQ(wholeBars(2.3, g), 4.0);
    BeatGrid sixEight { 120.0, 6, 8 };
    EXPECT_DOUBLE_EQ(sixEight.beatSeconds(), 0.25);
    EXPECT_DOUBLE_EQ(sixEight.barSeconds(), 1.5);
    EXPECT_DOUBLE_EQ(snapToGrid(2.9, 2.0), 2.0);
    EXPECT_DOUBLE_EQ(snapToGrid(3.1, 2.0), 4.0);
    EXPECT_DOUBLE_EQ(snapDown(3.9, 2.0), 2.0);
}

TEST(MidiRegion, RepeatsFromDrag)
{
    MidiRegion r { 2.0, 4.0, 2.0 };
    EXPECT_EQ(repeatsForDrag(r, 4.0), 1);
    EXPECT_EQ(repeatsForDrag(r, 5.2), 2);   // past half of the 2nd loop
    EXPECT_EQ(repeatsForDrag(r, 9.9), 4);
    EXPECT_EQ(repeatsForDrag(r, 0.0), 1);   // never less than one
}

TEST(MidiRegion, ExtendCopiesTheFirstLoop)
{
    MidiRegion r { 2.0, 4.0, 2.0 };
    const MidiNotes notes { note(0.5, 40), note(2.0, 60), note(3.0, 64), note(9.0, 70) };
    const MidiNotes result = setRegionRepeats(notes, r, 3);
    EXPECT_DOUBLE_EQ(r.end, 8.0);
    EXPECT_EQ(r.repeats(), 3);
    ASSERT_EQ(result.size(), 8u);
    // outside notes untouched, loop copied at +2 and +4
    EXPECT_DOUBLE_EQ(result[0].startTime, 0.5);
    EXPECT_DOUBLE_EQ(result[1].startTime, 2.0);
    EXPECT_DOUBLE_EQ(result[3].startTime, 4.0);
    EXPECT_EQ(result[3].pitch, 60);
    EXPECT_DOUBLE_EQ(result[6].startTime, 7.0);
    EXPECT_EQ(result[7].pitch, 70);
}

TEST(MidiRegion, ShrinkKeepsEditsAndDropsTheCutOff)
{
    MidiRegion r { 0.0, 6.0, 2.0 };
    // the 2nd repetition was edited (pitch 61), the 3rd will be cut off
    const MidiNotes notes { note(0.0, 60), note(2.0, 61), note(4.0, 60), note(7.0, 50) };
    const MidiNotes result = setRegionRepeats(notes, r, 2);
    EXPECT_DOUBLE_EQ(r.end, 4.0);
    ASSERT_EQ(result.size(), 3u);
    EXPECT_EQ(result[1].pitch, 61);
    EXPECT_EQ(result[2].pitch, 50); // after the region: untouched
}

TEST(MidiPitchView, FitShowsAllNotesAtLeastTwoOctaves)
{
    PitchView v = fitPitchView({ note(0, 60), note(1, 64) });
    EXPECT_TRUE(v.fitAll);
    EXPECT_LE(v.low, 60);
    EXPECT_GE(v.high, 64);
    EXPECT_EQ(v.high - v.low, 24);
    v = fitPitchView({ note(0, 20), note(1, 100) });
    EXPECT_EQ(v.low, 20);
    EXPECT_EQ(v.high, 100);
    v = fitPitchView({ note(0, 1) });
    EXPECT_EQ(v.low, 0);
}

TEST(MidiPitchView, ScrollKeepsSpanInRange)
{
    PitchView v { 48, 72, true };
    v = scrollPitchView(v, 4);
    EXPECT_EQ(v.low, 52);
    EXPECT_EQ(v.high, 76);
    EXPECT_FALSE(v.fitAll);
    v = scrollPitchView(v, 200);
    EXPECT_EQ(v.high, 127);
    EXPECT_EQ(v.high - v.low, 24);
    v = scrollPitchView(v, -500);
    EXPECT_EQ(v.low, 0);
}

TEST(MidiPitchView, ZoomAroundAPitch)
{
    PitchView v { 36, 84, false }; // 49 rows
    PitchView in = zoomPitchView(v, 0.5, 60);
    EXPECT_LT(in.rows(), v.rows());
    EXPECT_LE(in.low, 60);
    EXPECT_GE(in.high, 60);
    PitchView out = zoomPitchView(v, 4.0, 60);
    EXPECT_EQ(out.rows(), 128);
    EXPECT_EQ(out.low, 0);
    PitchView tiny = zoomPitchView(PitchView { 60, 71, false }, 0.1, 65);
    EXPECT_EQ(tiny.rows(), MIN_PITCH_ROWS);
}

TEST(MidiRegion, PartialExtendOnTheSnapGrid)
{
    MidiRegion r { 0.0, 2.0, 2.0 };
    const MidiNotes notes { note(0.0, 60, 0.4), note(1.0, 62, 0.8) };
    // to 3.5 s: one full copy would end at 4, so the 2nd loop is partial
    const MidiNotes result = setRegionEnd(notes, r, 3.5);
    EXPECT_DOUBLE_EQ(r.end, 3.5);
    ASSERT_EQ(result.size(), 4u);
    EXPECT_DOUBLE_EQ(result[2].startTime, 2.0);
    EXPECT_DOUBLE_EQ(result[3].startTime, 3.0);
    EXPECT_DOUBLE_EQ(result[3].duration, 0.5); // cut at the new end
    // shorter than one loop
    MidiRegion r2 { 0.0, 2.0, 2.0 };
    const MidiNotes shorter = setRegionEnd(notes, r2, 0.5);
    ASSERT_EQ(shorter.size(), 1u);
    EXPECT_DOUBLE_EQ(r2.end, 0.5);
}

TEST(MidiFollow, KeyChangeTakesTheShortestWay)
{
    EXPECT_EQ(keyChangeSemitones(0, 2), 2);    // C -> D: up 2
    EXPECT_EQ(keyChangeSemitones(0, 10), -2);  // C -> A#: down 2
    EXPECT_EQ(keyChangeSemitones(11, 0), 1);   // B -> C: up 1
    EXPECT_EQ(keyChangeSemitones(0, 6), 6);
    EXPECT_EQ(keyChangeSemitones(-1, 4), 0);   // no key before
    EXPECT_EQ(keyChangeSemitones(4, -1), 0);
    const MidiNotes t = transposeNotes({ note(0, 60), note(0, 126) }, 3);
    EXPECT_EQ(t[0].pitch, 63);
    EXPECT_EQ(t[1].pitch, 127); // clamped
}

TEST(MidiFollow, KeyMovesByRelativeMajorLikePatterns)
{
    // A pattern (C major / A minor) put into a key moves as far as a key change from C major would
    EXPECT_EQ(keyMoveSemitones(-1, false, 2, false), 2);    // no key = C major -> D major
    EXPECT_EQ(keyMoveSemitones(-1, false, 2, true), 5);     // D minor: F major's notes
    EXPECT_EQ(keyMoveSemitones(0, false, 9, true), 0);      // C major -> A minor: same notes
    EXPECT_EQ(keyMoveSemitones(0, false, 0, true), 3);      // C major -> C minor: E♭ major's notes
    EXPECT_EQ(keyMoveSemitones(0, true, 0, false), -3);
    EXPECT_EQ(keyMoveSemitones(0, false, 7, false), -5);    // smallest move
    EXPECT_EQ(keyMoveSemitones(0, false, 6, false), 6);
    // A pattern added in D minor, then the key goes to E minor: same as adding it in E minor
    const int addedInD = keyMoveSemitones(-1, false, 2, true);
    const int thenToE = keyMoveSemitones(2, true, 4, true);
    EXPECT_EQ(((addedInD + thenToE) % 12 + 12) % 12, ((keyMoveSemitones(-1, false, 4, true)) % 12 + 12) % 12);
}

TEST(MidiFollow, TransposeStaysInTheMidiRange)
{
    const MidiNotes notes { note(0, 10), note(0, 120) };
    EXPECT_TRUE(canTranspose(notes, 7));
    EXPECT_FALSE(canTranspose(notes, 12));
    EXPECT_FALSE(canTranspose(notes, -12));
    EXPECT_TRUE(canTranspose({}, 48));
}

TEST(MidiFollow, TempoChangeKeepsBeats)
{
    MidiNotes notes { note(1.0, 60, 0.5) };
    MidiRegions regions { { 0.0, 2.0, 2.0 } };
    scaleTiming(notes, regions, 120.0, 60.0); // half the tempo: twice as long
    EXPECT_DOUBLE_EQ(notes[0].startTime, 2.0);
    EXPECT_DOUBLE_EQ(notes[0].duration, 1.0);
    EXPECT_DOUBLE_EQ(regions[0].end, 4.0);
    EXPECT_DOUBLE_EQ(regions[0].loopLength, 4.0);
}

TEST(MidiRegion, MoveTakesItsNotesAlong)
{
    MidiRegion r { 2.0, 4.0, 2.0 };
    const MidiNotes notes { note(1.0, 50), note(2.0, 60), note(3.5, 62), note(4.0, 70) };
    const MidiNotes moved = moveRegion(notes, r, 6.0);
    EXPECT_DOUBLE_EQ(r.start, 6.0);
    EXPECT_DOUBLE_EQ(r.end, 8.0);
    ASSERT_EQ(moved.size(), 4u);
    EXPECT_DOUBLE_EQ(moved[0].startTime, 1.0);  // before the box: stays
    EXPECT_DOUBLE_EQ(moved[1].startTime, 4.0);  // at the old end: not in the box, stays
    EXPECT_DOUBLE_EQ(moved[2].startTime, 6.0);
    EXPECT_DOUBLE_EQ(moved[3].startTime, 7.5);
    EXPECT_EQ(withoutRegionNotes(notes, MidiRegion { 2.0, 4.0, 2.0 }).size(), 2u);
}

TEST(MidiRegion, FadeGain)
{
    MidiRegion r { 0.0, 4.0, 4.0 };
    r.fadeIn = 1.0;
    r.fadeOut = 2.0;
    EXPECT_DOUBLE_EQ(regionFadeGain(r, 0.0), 0.0);
    EXPECT_NEAR(regionFadeGain(r, 0.5), 0.5, 1e-9);   // linear by default
    EXPECT_DOUBLE_EQ(regionFadeGain(r, 1.5), 1.0);
    EXPECT_NEAR(regionFadeGain(r, 3.0), 0.5, 1e-9);
    EXPECT_NEAR(regionFadeGain(r, 4.0), 0.0, 1e-9);
    // A bent curve: one point high up
    r.fadeInCurve = { 0.9 };
    EXPECT_GT(regionFadeGain(r, 0.5), 0.8);
}

TEST(MidiRegion, FadeCurvePointsStartAtOneAndResample)
{
    EXPECT_EQ(fadeCurvePoints({}).size(), 1u);
    EXPECT_DOUBLE_EQ(fadeCurvePoints({})[0], 0.5);
    const auto three = resampleFadeCurve({}, 3);
    ASSERT_EQ(three.size(), 3u);
    EXPECT_NEAR(three[0], 0.25, 1e-6); // still a straight line
    EXPECT_NEAR(three[2], 0.75, 1e-6);
    EXPECT_EQ(resampleFadeCurve(three, 99).size(), static_cast<size_t>(FadeSpline::maxPoints));
}

TEST(MidiMix, DecibelConversion)
{
    EXPECT_DOUBLE_EQ(dbToGain(0.0), 1.0);
    EXPECT_NEAR(dbToGain(-6.0), 0.501, 1e-3);
    EXPECT_DOUBLE_EQ(dbToGain(-60.0), 0.0);
    EXPECT_NEAR(gainToDb(dbToGain(-12.0)), -12.0, 1e-9);
    EXPECT_DOUBLE_EQ(gainToDb(0.0), -60.0);
}

// ---- trimming a loop box by its sides, and pasting notes

namespace {
//! A 2-bar box (4 s) with a 1-bar loop (2 s) repeated twice: notes at 0, 1 and 2, 3; one loose note at 5
MidiNotes trimFixture(MidiRegion& r)
{
    r.start = 0.0;
    r.end = 4.0;
    r.loopLength = 2.0;
    return { note(0.0, 60, 0.5), note(1.0, 62, 1.5), note(2.0, 60, 0.5), note(3.0, 62, 1.5), note(5.0, 70) };
}
}

TEST(MidiRegion, TrimEndCutsNotesAndShrinksTheLoop)
{
    MidiRegion r;
    const MidiNotes notes = trimFixture(r);
    r.fadeOut = 3.0;
    const MidiNotes out = trimRegion(notes, r, 0.0, 1.5);
    ASSERT_EQ(out.size(), 3u); // 0, 1 (cut) and the loose note
    EXPECT_DOUBLE_EQ(out[1].startTime, 1.0);
    EXPECT_DOUBLE_EQ(out[1].duration, 0.5); // cut at the new end
    EXPECT_DOUBLE_EQ(out[2].startTime, 5.0);
    EXPECT_DOUBLE_EQ(r.end, 1.5);
    EXPECT_DOUBLE_EQ(r.loopLength, 1.5); // what is left is the loop
    EXPECT_DOUBLE_EQ(r.fadeOut, 1.5);    // kept inside the box
}

TEST(MidiRegion, TrimStartDropsNotesBeforeIt)
{
    MidiRegion r;
    const MidiNotes notes = trimFixture(r);
    const MidiNotes out = trimRegion(notes, r, 1.0, 4.0);
    ASSERT_EQ(out.size(), 4u); // 1, 2, 3 and the loose note
    EXPECT_DOUBLE_EQ(out[0].startTime, 1.0);
    EXPECT_DOUBLE_EQ(r.start, 1.0);
    EXPECT_DOUBLE_EQ(r.loopLength, 2.0); // still longer than a loop
}

TEST(MidiRegion, TrimOutwardsFillsWithTheLoop)
{
    MidiRegion r;
    const MidiNotes notes = trimFixture(r);
    MidiRegion shorter = r;
    const MidiNotes cut = trimRegion(notes, shorter, 2.0, 4.0); // keep the second loop
    MidiRegion back = shorter;
    const MidiNotes restored = trimRegion(cut, back, 0.0, 6.0);  // out again on both sides
    std::vector<double> starts;
    for (const MidiNote& n : restored) {
        if (n.pitch != 70) {
            starts.push_back(n.startTime);
        }
    }
    EXPECT_EQ(starts, (std::vector<double> { 0.0, 1.0, 2.0, 3.0, 4.0, 5.0 }));
    EXPECT_DOUBLE_EQ(back.start, 0.0);
    EXPECT_DOUBLE_EQ(back.end, 6.0);
}

TEST(MidiRegion, PastedNotesStayInTheirBox)
{
    MidiRegion box;
    box.start = 0.0;
    box.end = 2.0;
    box.loopLength = 2.0;
    const MidiNotes clip = { note(0.0, 60, 0.5), note(0.5, 64, 1.0), note(1.0, 67) };
    const MidiNotes existing = { note(1.5, 60) };
    // Pasted at 1.0: 60 at 1.0, 64 at 1.5 (cut at 2.0), 67 at 2.0 is past the box
    MidiNotes out = pastedNotes(clip, 1.0, &box, existing);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_DOUBLE_EQ(out[1].startTime, 1.5);
    EXPECT_DOUBLE_EQ(out[1].duration, 0.5);
    // Without a box everything lands; a note on top of an existing one is left out
    out = pastedNotes(clip, 1.5, nullptr, existing);
    EXPECT_EQ(out.size(), 2u);
}

// daw/main: Quantize (120 BPM: a whole note is 2 s, a 1/16 step 0.125 s)
TEST(MidiQuantize, StartsSnapToTheGridAndKeepTheirLength)
{
    const MidiNotes notes = { note(0.14, 60, 0.2), note(0.30, 62, 0.1) };
    const MidiNotes q = quantizeNotes(notes, quantizeSettings(16, false, false), 2.0);
    ASSERT_EQ(q.size(), 2u);
    EXPECT_NEAR(q[0].startTime, 0.125, 1e-9);
    EXPECT_NEAR(q[0].duration, 0.2, 1e-9);
    EXPECT_NEAR(q[1].startTime, 0.25, 1e-9);
}

TEST(MidiQuantize, LengthsSnapTooAndKeepAtLeastOneStep)
{
    const MidiNotes notes = { note(0.01, 60, 0.02), note(0.5, 62, 0.33) };
    const MidiNotes q = quantizeNotes(notes, quantizeSettings(8, false, true), 2.0); // step 0.25
    ASSERT_EQ(q.size(), 2u);
    EXPECT_NEAR(q[0].startTime, 0.0, 1e-9);
    EXPECT_NEAR(q[0].duration, 0.25, 1e-9);
    EXPECT_NEAR(q[1].duration, 0.25, 1e-9); // ends at 0.83 -> 0.75
}

TEST(MidiQuantize, TripletsAndStrength)
{
    QuantizeSettings t = quantizeSettings(8, true, false); // step 0.25 * 2/3
    EXPECT_NEAR(quantizeStep(t, 2.0), 1.0 / 6.0, 1e-12);
    const MidiNotes q = quantizeNotes({ note(0.18, 60) }, t, 2.0);
    EXPECT_NEAR(q[0].startTime, 1.0 / 6.0, 1e-9);

    QuantizeSettings half = quantizeSettings(4, false, false);
    half.strength = 0.5;
    const MidiNotes h = quantizeNotes({ note(0.2, 60) }, half, 2.0); // grid 0.5 -> halfway from 0.2 to 0
    EXPECT_NEAR(h[0].startTime, 0.1, 1e-9);
}

TEST(MidiQuantize, SamePitchOnTheSameStartKeepsTheLouder)
{
    MidiNote soft = note(0.24, 60);
    soft.velocity = 40;
    MidiNote loud = note(0.26, 60);
    loud.velocity = 110;
    const MidiNotes q = quantizeNotes({ soft, loud, note(0.26, 64) }, quantizeSettings(8, false, false), 2.0);
    ASSERT_EQ(q.size(), 2u);
    EXPECT_EQ(q[0].velocity, 110);
    EXPECT_EQ(q[1].pitch, 64);
}

TEST(MidiQuantize, BoxNotesStayInTheirBoxAndOthersAreUntouched)
{
    MidiRegion box;
    box.start = 2.0;
    box.end = 4.0;
    box.loopLength = 2.0;
    const MidiNotes notes = { note(1.03, 60), note(2.01, 62), note(3.95, 64, 0.5) };
    const MidiNotes q = quantizeTrackNotes(notes, { box }, 0, quantizeSettings(4, false, false), 2.0); // step 0.5
    ASSERT_EQ(q.size(), 3u);
    EXPECT_NEAR(q[0].startTime, 1.03, 1e-9); // outside the box
    EXPECT_NEAR(q[1].startTime, 2.0, 1e-9);
    EXPECT_NEAR(q[2].startTime, 3.5, 1e-9);  // 4.0 is the box end: the line before it
    EXPECT_LE(q[2].startTime + q[2].duration, 4.0 + 1e-9);

    const MidiNotes all = quantizeTrackNotes(notes, { box }, -1, quantizeSettings(4, false, false), 2.0);
    EXPECT_NEAR(all[0].startTime, 1.0, 1e-9); // loose notes snap freely in whole-track mode
}
