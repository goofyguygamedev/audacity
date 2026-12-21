/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030), on synthesized voices whose notes are known
*/
#include <cmath>
#include <random>
#include <vector>

#include <gtest/gtest.h>

#include "voicemidi/voicetracker.h"

using namespace au::voicemidi;

namespace {
constexpr double RATE = 48000.0;
constexpr double PI = 3.14159265358979323846;

double hz(double midi) { return 440.0 * std::pow(2.0, (midi - 69.0) / 12.0); }

//! A sung-vowel-like tone: harmonics falling off, with a bump around 700 Hz (a rough "ah")
struct Voice {
    double phase = 0.0;
    float next(double frequency, double amplitude, double rate = RATE)
    {
        phase += frequency / rate;
        phase -= std::floor(phase);
        double s = 0.0;
        for (int h = 1; h <= 12; ++h) {
            const double f = frequency * h;
            if (f > rate * 0.45) {
                break;
            }
            const double formant = 1.0 + 1.5 * std::exp(-std::pow((f - 700.0) / 300.0, 2.0));
            s += formant / h * std::sin(2.0 * PI * h * phase);
        }
        return static_cast<float>(amplitude * s * 0.5);
    }
};

struct Timed {
    VoiceEvent event;
    double time = 0.0;
};

//! Feeds `samples` in blocks of `block` and records the events with the time of their block's end
std::vector<Timed> run(VoiceTracker& tracker, const std::vector<float>& samples, size_t block = 256, double rate = RATE)
{
    std::vector<Timed> result;
    VoiceEvent events[64];
    for (size_t pos = 0; pos < samples.size(); pos += block) {
        const size_t n = std::min(block, samples.size() - pos);
        const size_t count = tracker.process(samples.data() + pos, n, events, 64);
        for (size_t i = 0; i < count; ++i) {
            result.push_back({ events[i], (pos + n) / rate });
        }
    }
    const size_t count = tracker.flush(events, 64);
    for (size_t i = 0; i < count; ++i) {
        result.push_back({ events[i], samples.size() / rate });
    }
    return result;
}

std::vector<Timed> noteOns(const std::vector<Timed>& events)
{
    std::vector<Timed> result;
    for (const auto& e : events) {
        if (e.event.type == VoiceEvent::Type::NoteOn) {
            result.push_back(e);
        }
    }
    return result;
}

void silence(std::vector<float>& out, double seconds, double rate = RATE)
{
    out.insert(out.end(), static_cast<size_t>(seconds * rate), 0.0f);
}

void tone(std::vector<float>& out, Voice& voice, double midi, double seconds, double amplitude = 0.3, double rate = RATE)
{
    const size_t n = static_cast<size_t>(seconds * rate);
    for (size_t i = 0; i < n; ++i) {
        out.push_back(voice.next(hz(midi), amplitude, rate));
    }
}

//! Only one note sounds at a time and every note-on is followed by its note-off
void expectBalanced(const std::vector<Timed>& events)
{
    int sounding = -1;
    for (const auto& e : events) {
        if (e.event.type == VoiceEvent::Type::NoteOn) {
            EXPECT_EQ(sounding, -1) << "two notes at once at " << e.time;
            sounding = e.event.pitch;
        } else {
            EXPECT_EQ(sounding, e.event.pitch) << "note-off for a note not sounding at " << e.time;
            sounding = -1;
        }
    }
    EXPECT_EQ(sounding, -1);
}
}

TEST(VoiceTracker, SungNotesComeOutAsTheirNotesQuickly)
{
    for (int midi : { 45, 48, 52, 57, 60, 64, 67, 72, 76, 79, 84 }) {
        VoiceTracker tracker(RATE);
        Voice voice;
        std::vector<float> samples;
        silence(samples, 0.1);
        tone(samples, voice, midi, 0.5);
        silence(samples, 0.2);
        const auto events = run(tracker, samples);
        const auto ons = noteOns(events);
        ASSERT_EQ(ons.size(), 1u) << "note " << midi;
        EXPECT_EQ(ons[0].event.pitch, midi);
        // From the start of the tone to the note-on (block end, so up to 5 ms late here)
        const double latency = ons[0].time - 0.1;
        EXPECT_LE(latency, midi >= 52 ? 0.045 : 0.055) << "note " << midi;
        // And it stops soon after the voice does
        ASSERT_EQ(events.back().event.type, VoiceEvent::Type::NoteOff);
        EXPECT_LE(events.back().time - 0.6, 0.07);
        expectBalanced(events);
    }
}

TEST(VoiceTracker, LowHumIsFound)
{
    VoiceTracker tracker(RATE);
    Voice voice;
    std::vector<float> samples;
    tone(samples, voice, 40, 0.5); // E2, 82 Hz
    const auto ons = noteOns(run(tracker, samples));
    ASSERT_EQ(ons.size(), 1u);
    EXPECT_EQ(ons[0].event.pitch, 40);
}

TEST(VoiceTracker, VibratoDoesNotTrill)
{
    VoiceTracker tracker(RATE);
    Voice voice;
    std::vector<float> samples;
    const size_t n = static_cast<size_t>(1.5 * RATE);
    for (size_t i = 0; i < n; ++i) {
        const double t = i / RATE;
        const double midi = 62.0 + 0.5 * std::sin(2.0 * PI * 5.5 * t); // ±50 cents
        samples.push_back(voice.next(hz(midi), 0.3));
    }
    const auto events = run(tracker, samples);
    const auto ons = noteOns(events);
    ASSERT_EQ(ons.size(), 1u);
    EXPECT_EQ(ons[0].event.pitch, 62);
    expectBalanced(events);
}

TEST(VoiceTracker, LegatoMelodyMovesNoteByNote)
{
    VoiceTracker tracker(RATE);
    Voice voice;
    std::vector<float> samples;
    const std::vector<int> melody { 60, 62, 64, 65, 67, 64, 60, 72, 60 };
    for (int midi : melody) {
        tone(samples, voice, midi, 0.2);
    }
    const auto events = run(tracker, samples);
    const auto ons = noteOns(events);
    ASSERT_EQ(ons.size(), melody.size());
    for (size_t i = 0; i < melody.size(); ++i) {
        EXPECT_EQ(ons[i].event.pitch, melody[i]) << "note " << i;
        // Each change is heard within 45 ms of the voice changing
        EXPECT_LE(ons[i].time - 0.2 * i, 0.045) << "note " << i;
    }
    expectBalanced(events);
}

TEST(VoiceTracker, SilenceNoiseAndQuietSoundsPlayNothing)
{
    std::mt19937 rng(7);
    std::normal_distribution<float> noise(0.0f, 1.0f);
    std::vector<float> samples;
    silence(samples, 0.3);
    for (int i = 0; i < RATE; ++i) {
        samples.push_back(0.1f * noise(rng)); // loud breath / hiss, about -20 dBFS
    }
    Voice voice;
    tone(samples, voice, 60, 0.5, 0.002); // a tone under the gate
    VoiceTracker tracker(RATE);
    EXPECT_TRUE(noteOns(run(tracker, samples)).empty());
}

TEST(VoiceTracker, SensitivityMovesTheGate)
{
    EXPECT_DOUBLE_EQ(gateForSensitivity(0.0), -25.0);
    EXPECT_DOUBLE_EQ(gateForSensitivity(1.0), -65.0);
    EXPECT_DOUBLE_EQ(gateForSensitivity(0.5), -45.0);

    Voice voice;
    std::vector<float> samples;
    tone(samples, voice, 60, 0.4, 0.01); // about -45 dBFS
    VoiceTracker deaf(RATE);
    deaf.setSettings({ 0, gateForSensitivity(0.0) });
    EXPECT_TRUE(noteOns(run(deaf, samples)).empty());
    VoiceTracker keen(RATE);
    keen.setSettings({ 0, gateForSensitivity(1.0) });
    EXPECT_EQ(noteOns(run(keen, samples)).size(), 1u);
}

TEST(VoiceTracker, TheSameNoteSungAgainStrikesAgain)
{
    VoiceTracker tracker(RATE);
    Voice voice;
    std::vector<float> samples;
    tone(samples, voice, 64, 0.3);
    tone(samples, voice, 64, 0.025, 0.0005); // a short dip (a consonant)
    tone(samples, voice, 64, 0.3);
    silence(samples, 0.2);
    tone(samples, voice, 64, 0.3); // after a real gap
    const auto events = run(tracker, samples);
    const auto ons = noteOns(events);
    ASSERT_EQ(ons.size(), 3u);
    for (const auto& on : ons) {
        EXPECT_EQ(on.event.pitch, 64);
    }
    expectBalanced(events);
}

TEST(VoiceTracker, OctaveShiftMovesNotesAndStopsTheSoundingOne)
{
    VoiceTracker tracker(RATE);
    tracker.setSettings({ 1, -45.0 });
    Voice voice;
    std::vector<float> samples;
    tone(samples, voice, 55, 0.3);
    auto events = run(tracker, samples);
    auto ons = noteOns(events);
    ASSERT_EQ(ons.size(), 1u);
    EXPECT_EQ(ons[0].event.pitch, 67);

    // Change the shift while singing: the old note stops, the new one starts
    VoiceTracker live(RATE);
    VoiceEvent out[64];
    std::vector<VoiceEvent> all;
    std::vector<float> first;
    tone(first, voice, 55, 0.2);
    size_t n = live.process(first.data(), first.size(), out, 64);
    all.insert(all.end(), out, out + n);
    live.setSettings({ -1, -45.0 });
    n = live.process(first.data(), first.size(), out, 64);
    all.insert(all.end(), out, out + n);
    n = live.flush(out, 64);
    all.insert(all.end(), out, out + n);
    ASSERT_EQ(all.size(), 4u);
    EXPECT_EQ(all[0].type, VoiceEvent::Type::NoteOn);
    EXPECT_EQ(all[0].pitch, 55);
    EXPECT_EQ(all[1].type, VoiceEvent::Type::NoteOff);
    EXPECT_EQ(all[1].pitch, 55);
    EXPECT_EQ(all[2].type, VoiceEvent::Type::NoteOn);
    EXPECT_EQ(all[2].pitch, 43);
    EXPECT_EQ(all[3].type, VoiceEvent::Type::NoteOff);
}

TEST(VoiceTracker, ABriefOctaveSlipIsIgnored)
{
    VoiceTracker tracker(RATE);
    Voice voice;
    std::vector<float> samples;
    tone(samples, voice, 57, 0.3);
    tone(samples, voice, 69, 0.006);
    tone(samples, voice, 57, 0.3);
    const auto ons = noteOns(run(tracker, samples));
    ASSERT_EQ(ons.size(), 1u);
    EXPECT_EQ(ons[0].event.pitch, 57);
}

TEST(VoiceTracker, BlockSizeAndInputRateDoNotChangeTheNotes)
{
    Voice voice;
    std::vector<float> samples;
    for (int midi : { 60, 67, 64, 72 }) {
        tone(samples, voice, midi, 0.25);
    }
    VoiceTracker a(RATE);
    VoiceTracker b(RATE);
    const auto big = noteOns(run(a, samples, 4096));
    const auto odd = noteOns(run(b, samples, 37));
    ASSERT_EQ(big.size(), odd.size());
    for (size_t i = 0; i < big.size(); ++i) {
        EXPECT_EQ(big[i].event.pitch, odd[i].event.pitch);
    }

    const double cd = 44100.0;
    Voice voice2;
    std::vector<float> at44;
    for (int midi : { 60, 67, 64, 72 }) {
        tone(at44, voice2, midi, 0.25, 0.3, cd);
    }
    VoiceTracker c(cd);
    const auto ons = noteOns(run(c, at44, 256, cd));
    ASSERT_EQ(ons.size(), 4u);
    EXPECT_EQ(ons[0].event.pitch, 60);
    EXPECT_EQ(ons[1].event.pitch, 67);
    EXPECT_EQ(ons[2].event.pitch, 64);
    EXPECT_EQ(ons[3].event.pitch, 72);
}

TEST(VoiceTracker, LouderSingingGivesHigherVelocity)
{
    Voice voice;
    std::vector<float> soft;
    std::vector<float> loud;
    tone(soft, voice, 60, 0.3, 0.02);
    tone(loud, voice, 60, 0.3, 0.5);
    VoiceTracker a(RATE);
    VoiceTracker b(RATE);
    const auto s = noteOns(run(a, soft));
    const auto l = noteOns(run(b, loud));
    ASSERT_EQ(s.size(), 1u);
    ASSERT_EQ(l.size(), 1u);
    EXPECT_LT(s[0].event.velocity, l[0].event.velocity);
}
