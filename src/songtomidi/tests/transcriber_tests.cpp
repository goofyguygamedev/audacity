/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI (ADR-0029), on synthesized audio whose notes are known
*/
#include <algorithm>
#include <cmath>
#include <random>
#include <set>

#include <gtest/gtest.h>

#include "songtomidi/internal/beatfinder.h"
#include "songtomidi/internal/transcriber.h"

using namespace au::songtomidi;

namespace {
constexpr double RATE = 44100.0;
constexpr double PI = 3.14159265358979323846;

struct Tone {
    double start;
    double duration;
    int pitch;
};

//! Plucked-string-like notes: a few harmonics that die away
std::vector<float> play(const std::vector<Tone>& tones, double length, double attack = 0.004)
{
    std::vector<float> audio(static_cast<size_t>(length * RATE), 0.0f);
    for (const Tone& tone : tones) {
        const double f = 440.0 * std::pow(2.0, (tone.pitch - 69) / 12.0);
        const size_t first = static_cast<size_t>(tone.start * RATE);
        const size_t count = static_cast<size_t>(tone.duration * RATE);
        for (size_t i = 0; i < count && first + i < audio.size(); ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double gain = std::min({ 1.0, t / attack, (tone.duration - t) / 0.01 }) * std::exp(-1.5 * t);
            double v = 0.0;
            for (int h = 1; h <= 6; ++h) {
                v += std::sin(2.0 * PI * f * h * t) / (h * h);
            }
            audio[first + i] += static_cast<float>(0.2 * gain * v);
        }
    }
    return audio;
}

void addKick(std::vector<float>& audio, double start)
{
    const size_t first = static_cast<size_t>(start * RATE);
    for (size_t i = 0; i < static_cast<size_t>(0.25 * RATE) && first + i < audio.size(); ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double phase = 2.0 * PI * (50.0 * t + 120.0 * 0.03 * (1.0 - std::exp(-t / 0.03)));
        audio[first + i] += static_cast<float>(0.7 * std::exp(-t / 0.08) * std::sin(phase));
    }
}

void addNoise(std::vector<float>& audio, double start, double decay, double gain, bool bright)
{
    std::mt19937 random(7);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    const size_t first = static_cast<size_t>(start * RATE);
    float last = 0.0f;
    float last2 = 0.0f;
    for (size_t i = 0; i < static_cast<size_t>(decay * 6.0 * RATE) && first + i < audio.size(); ++i) {
        const double t = static_cast<double>(i) / RATE;
        const float n = noise(random);
        // Two differences in a row leave mostly the top octave: a hi-hat
        const float v = bright ? (n - 2.0f * last + last2) * 0.35f : n;
        last2 = last;
        last = n;
        double s = gain * std::exp(-t / decay) * v;
        if (!bright) {
            s += gain * std::exp(-t / 0.05) * std::sin(2.0 * PI * 200.0 * t);
        }
        audio[first + i] += static_cast<float>(s);
    }
}

const PitchModel& model()
{
    static PitchModel loaded;
    if (!loaded.isLoaded()) {
        EXPECT_TRUE(loaded.load(std::string(DAW_TEST_TRANSCRIPTION_DIR) + "/basic-pitch.weights"));
    }
    return loaded;
}

TranscribeSettings settingsFor(Part part, Timing timing = Timing::AsPlayed)
{
    TranscribeSettings settings;
    settings.part = part;
    settings.timing = timing;
    return settings;
}

//! Every tone was heard, once, within 60 ms, and nothing else was
void expectHeard(const std::vector<Tone>& tones, const std::vector<HeardNote>& notes)
{
    EXPECT_EQ(notes.size(), tones.size());
    for (const Tone& tone : tones) {
        const auto n = std::count_if(notes.begin(), notes.end(), [&tone](const HeardNote& note) {
            return note.pitch == tone.pitch && std::abs(note.start - tone.start) < 0.06;
        });
        EXPECT_EQ(n, 1) << "pitch " << tone.pitch << " at " << tone.start;
    }
}

std::vector<double> startsOf(const Transcription& t, int pitch)
{
    std::vector<double> starts;
    for (const HeardNote& n : t.notes) {
        if (n.pitch == pitch) {
            starts.push_back(n.start);
        }
    }
    return starts;
}
}

TEST(AudioToMidi, RefusesFilesThatAreNotTheModel)
{
    PitchModel m;
    EXPECT_FALSE(m.load(std::string(DAW_TEST_TRANSCRIPTION_DIR) + "/README.md"));
    EXPECT_FALSE(m.load(std::string(DAW_TEST_TRANSCRIPTION_DIR) + "/missing.weights"));
    EXPECT_FALSE(m.isLoaded());
}

TEST(AudioToMidi, HearsAMelody)
{
    std::vector<Tone> tones;
    const int scale[] = { 60, 62, 64, 65, 67, 69, 71, 72 };
    for (int i = 0; i < 8; ++i) {
        tones.push_back({ 0.5 + i * 0.5, 0.45, scale[i] });
    }
    expectHeard(tones, transcribe(play(tones, 5.0), RATE, settingsFor(Part::Melody), model()).notes);
}

TEST(AudioToMidi, HearsABassLine)
{
    std::vector<Tone> tones;
    const int line[] = { 36, 43, 41, 38, 36, 31, 33, 35 };
    for (int i = 0; i < 8; ++i) {
        tones.push_back({ 0.5 + i * 0.5, 0.45, line[i] });
    }
    expectHeard(tones, transcribe(play(tones, 5.0), RATE, settingsFor(Part::Bass), model()).notes);
}

TEST(AudioToMidi, HearsChords)
{
    std::vector<Tone> tones;
    const int chords[][3] = { { 60, 64, 67 }, { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 } };
    for (int c = 0; c < 4; ++c) {
        for (const int pitch : chords[c]) {
            tones.push_back({ 0.5 + c, 0.95, pitch });
        }
    }
    const Transcription t = transcribe(play(tones, 5.0), RATE, settingsFor(Part::Chords), model());
    size_t found = 0;
    for (const Tone& tone : tones) {
        found += std::any_of(t.notes.begin(), t.notes.end(), [&tone](const HeardNote& n) {
            return n.pitch == tone.pitch && std::abs(n.start - tone.start) < 0.06;
        });
    }
    EXPECT_GE(found, 11u);
    EXPECT_LE(t.notes.size(), 15u);
}

TEST(AudioToMidi, HearsDrumsAndTheirTempo)
{
    // 8 bars at 126: kicks on 1 and 3, snares on 2 and 4, hats on the off-beats
    const double beat = 60.0 / 126.0;
    std::vector<float> audio(static_cast<size_t>(33 * beat * RATE), 0.0f);
    for (int b = 0; b < 32; ++b) {
        if (b % 2 == 0) {
            addKick(audio, b * beat);
        } else {
            addNoise(audio, b * beat, 0.05, 0.4, false);
        }
        addNoise(audio, (b + 0.5) * beat, 0.015, 0.3, true);
    }
    const Transcription t = transcribe(audio, RATE, settingsFor(Part::Drums, Timing::AudioBeat), PitchModel {});
    EXPECT_TRUE(t.clearBeat);
    EXPECT_NEAR(t.tempo, 126.0, 0.3);
    EXPECT_EQ(startsOf(t, 36).size(), 16u);
    EXPECT_EQ(startsOf(t, 38).size(), 16u);
    EXPECT_GE(startsOf(t, 42).size(), 30u);
    for (const double start : startsOf(t, 36)) {
        const double beats = start / beat;
        EXPECT_NEAR(beats, std::round(beats / 2.0) * 2.0, 0.08);
    }
}

TEST(AudioToMidi, NotesLandOnTheProjectsSixteenths)
{
    // Played up to 25 ms off a 120 BPM grid that begins 0.2 s into the audio
    std::vector<Tone> tones;
    const double off[] = { 0.02, -0.025, 0.01, -0.015, 0.025, 0.0 };
    for (int i = 0; i < 6; ++i) {
        tones.push_back({ 0.2 + 0.5 * (i + 1) + off[i], 0.4, 60 + i * 2 });
    }
    TranscribeSettings settings = settingsFor(Part::Melody, Timing::ProjectBeat);
    settings.projectTempo = 120.0;
    settings.projectOffset = 0.2;
    const Transcription t = transcribe(play(tones, 4.5), RATE, settings, model());
    ASSERT_EQ(t.notes.size(), 6u);
    for (int i = 0; i < 6; ++i) {
        EXPECT_NEAR(t.notes[i].start, 0.2 + 0.5 * (i + 1), 0.002);
    }
}

TEST(AudioToMidi, SilenceAndNothingGiveNoNotes)
{
    for (const Part part : { Part::Melody, Part::Bass, Part::Chords, Part::Drums }) {
        for (const size_t frames : { size_t(0), size_t(10), size_t(44100 * 3) }) {
            const Transcription t = transcribe(std::vector<float>(frames, 0.0f), RATE, settingsFor(part, Timing::AudioBeat), model());
            EXPECT_TRUE(t.notes.empty()) << static_cast<int>(part) << " " << frames;
            EXPECT_FALSE(t.clearBeat);
        }
    }
}

TEST(AudioToMidi, NoTwoNotesOfOnePitchOverlap)
{
    std::vector<Tone> tones;
    for (int i = 0; i < 16; ++i) {
        tones.push_back({ 0.2 + i * 0.125, 0.12, 48 });
        tones.push_back({ 0.2 + i * 0.25, 0.4, 64 + i % 3 });
    }
    for (const Timing timing : { Timing::AudioBeat, Timing::ProjectBeat, Timing::AsPlayed }) {
        Transcription t = transcribe(play(tones, 5.0), RATE, settingsFor(Part::Chords, timing), model());
        EXPECT_FALSE(t.notes.empty());
        EXPECT_TRUE(std::is_sorted(t.notes.begin(), t.notes.end(), [](const HeardNote& a, const HeardNote& b) { return a.start < b.start; }));
        for (size_t i = 0; i < t.notes.size(); ++i) {
            EXPECT_GE(t.notes[i].start, 0.0);
            EXPECT_GT(t.notes[i].duration, 0.0);
            EXPECT_GE(t.notes[i].velocity, 1);
            EXPECT_LE(t.notes[i].velocity, 127);
            for (size_t j = i + 1; j < t.notes.size(); ++j) {
                if (t.notes[i].pitch == t.notes[j].pitch) {
                    EXPECT_LE(t.notes[i].start + t.notes[i].duration, t.notes[j].start + 1e-6);
                }
            }
        }
    }
}

TEST(AudioToMidi, StopsWhenAsked)
{
    const std::vector<float> audio = play({ { 0.5, 0.5, 60 } }, 30.0);
    for (const Part part : { Part::Melody, Part::Drums }) {
        const Transcription t = transcribe(audio, RATE, settingsFor(part), model(), [](double) { return false; });
        EXPECT_TRUE(t.cancelled);
        EXPECT_TRUE(t.notes.empty());
    }
}

TEST(AudioToMidi, SensitivityNeverLosesNotes)
{
    std::vector<Tone> tones;
    for (int i = 0; i < 12; ++i) {
        tones.push_back({ 0.3 + i * 0.3, 0.25, 55 + (i * 5) % 12 });
    }
    const std::vector<float> audio = play(tones, 4.5);
    size_t last = 0;
    for (const double sensitivity : { 0.0, 0.5, 1.0 }) {
        TranscribeSettings settings = settingsFor(Part::Chords);
        settings.sensitivity = sensitivity;
        const size_t count = transcribe(audio, RATE, settings, model()).notes.size();
        EXPECT_GE(count + 1, last);
        last = count;
    }
    EXPECT_GT(last, 0u);
}
