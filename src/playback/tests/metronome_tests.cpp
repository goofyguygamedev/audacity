/*
* Audacity: A Digital Audio Editor
*
* daw/main: tests for the header-only metronome used by AudioIO.
*/
#include <gtest/gtest.h>

#include <random>
#include <vector>

#include "../../../au3/libraries/au3-audio-io/Metronome.h"

using namespace metronome;

namespace {
struct Beat {
    size_t frame;
    bool accent;
    bool operator==(const Beat& o) const { return frame == o.frame && accent == o.accent; }
};

//! Collects beats over [0, totalFrames) in chunks of the given sizes, as absolute frames
std::vector<Beat> collect(double rate, double tempo, int upper, int lower,
                          const std::vector<size_t>& chunks)
{
    std::vector<Beat> beats;
    size_t done = 0;
    for (size_t n : chunks) {
        const double t0 = done / rate;
        ForEachBeat(t0, 1.0 / rate, n, tempo, upper, lower, [&](size_t off, bool accent) {
            beats.push_back({ done + off, accent });
        });
        done += n;
    }
    return beats;
}
}

TEST(Metronome, BeatDuration)
{
    EXPECT_DOUBLE_EQ(BeatDuration(120.0, 4), 0.5);
    EXPECT_DOUBLE_EQ(BeatDuration(120.0, 8), 0.25);
    EXPECT_DOUBLE_EQ(BeatDuration(60.0, 4), 1.0);
}

TEST(Metronome, BeatsAndAccentsInOneBlock)
{
    // 120 BPM 4/4 at 48 kHz: one beat every 24000 frames; 2.5 s covers beats 0..4
    const auto beats = collect(48000.0, 120.0, 4, 4, { 120000 });
    const std::vector<Beat> expected{
        { 0, true }, { 24000, false }, { 48000, false }, { 72000, false }, { 96000, true } };
    EXPECT_EQ(beats, expected);
}

TEST(Metronome, ChunkingNeverDuplicatesOrDropsBeats)
{
    const double rate = 44100.0;
    for (double tempo : { 60.0, 120.0, 173.0, 97.3 }) {
        for (auto [upper, lower] : { std::pair{ 4, 4 }, std::pair{ 7, 8 }, std::pair{ 3, 4 } }) {
            const size_t total = 44100 * 10;
            const auto reference = collect(rate, tempo, upper, lower, { total });

            std::mt19937 rng(1234);
            std::uniform_int_distribution<size_t> sizes(1, 3000);
            std::vector<size_t> chunks;
            for (size_t done = 0; done < total;) {
                const size_t n = std::min(sizes(rng), total - done);
                chunks.push_back(n);
                done += n;
            }
            EXPECT_EQ(collect(rate, tempo, upper, lower, chunks), reference)
                << "tempo " << tempo << " sig " << upper << "/" << lower;
        }
    }
}

TEST(Metronome, ChunkBoundaryExactlyOnBeat)
{
    // Chunks of exactly one beat: every beat must land at offset 0 of its own chunk
    const auto beats = collect(48000.0, 120.0, 4, 4, { 24000, 24000, 24000, 24000, 24000 });
    ASSERT_EQ(beats.size(), 5u);
    for (size_t i = 0; i < beats.size(); ++i) {
        EXPECT_EQ(beats[i].frame, i * 24000);
    }
}

TEST(Metronome, MidSongStartAndNegativeTime)
{
    std::vector<Beat> beats;
    // Start at 1.25 s (beat 2.5 at 120 BPM): the first beat is at 1.5 s = 12000 frames in
    ForEachBeat(1.25, 1.0 / 48000.0, 48000, 120.0, 4, 4, [&](size_t off, bool accent) {
        beats.push_back({ off, accent });
    });
    // 1.25 s .. 2.25 s holds beat 3 (1.5 s) and beat 4 (2.0 s, the downbeat of bar 2)
    ASSERT_EQ(beats.size(), 2u);
    EXPECT_EQ(beats[0], (Beat { 12000, false }));
    EXPECT_EQ(beats[1], (Beat { 36000, true }));

    // Nothing before time 0
    beats.clear();
    ForEachBeat(-1.0, 1.0 / 48000.0, 48010, 120.0, 4, 4, [&](size_t off, bool accent) {
        beats.push_back({ off, accent });
    });
    ASSERT_EQ(beats.size(), 1u);
    EXPECT_EQ(beats.front(), (Beat { 48000, true })); // t = 0 is 1 s (48000 frames) in
}

TEST(Metronome, InvalidParametersProduceNothing)
{
    int calls = 0;
    auto count = [&](size_t, bool) { ++calls; };
    ForEachBeat(0.0, 1.0 / 48000.0, 48000, 0.0, 4, 4, count);
    ForEachBeat(0.0, 1.0 / 48000.0, 48000, 120.0, 0, 4, count);
    ForEachBeat(0.0, 1.0 / 48000.0, 48000, 120.0, 4, 0, count);
    ForEachBeat(0.0, 0.0, 48000, 120.0, 4, 4, count);
    ForEachBeat(0.0, -1.0 / 48000.0, 48000, 120.0, 4, 4, count);
    EXPECT_EQ(calls, 0);
}

TEST(Metronome, ChunkedRenderMatchesSingleRender)
{
    const double rate = 48000.0;
    const size_t total = 96000;
    Metronome a, b;
    a.Prepare(rate);
    b.Prepare(rate);

    std::vector<float> whole(total, 0.0f);
    a.Render(whole.data(), total, 0.0, 1.0 / rate, 120.0, 4, 4, 0.5f);

    std::vector<float> pieces(total, 0.0f);
    // Odd chunk sizes so clicks straddle chunk boundaries
    for (size_t done = 0; done < total;) {
        const size_t n = std::min<size_t>(331, total - done);
        b.Render(pieces.data() + done, n, done / rate, 1.0 / rate, 120.0, 4, 4, 0.5f);
        done += n;
    }

    for (size_t i = 0; i < total; ++i) {
        ASSERT_FLOAT_EQ(whole[i], pieces[i]) << "frame " << i;
    }

    // Clicks are present at beat starts and silent between them
    float peak = 0.0f;
    for (size_t i = 0; i < 2000; ++i) {
        peak = std::max(peak, std::abs(whole[i]));
    }
    EXPECT_GT(peak, 0.1f);
    EXPECT_FLOAT_EQ(whole[10000], 0.0f);
}

TEST(Metronome, ResetStopsTail)
{
    Metronome m;
    m.Prepare(48000.0);
    std::vector<float> buf(100, 0.0f);
    m.Render(buf.data(), buf.size(), 0.0, 1.0 / 48000.0, 120.0, 4, 4, 1.0f); // starts a click
    m.Reset();
    std::vector<float> next(100, 0.0f);
    m.Render(next.data(), next.size(), 100 / 48000.0, 1.0 / 48000.0, 120.0, 4, 4, 1.0f);
    for (float v : next) {
        EXPECT_FLOAT_EQ(v, 0.0f);
    }
}
