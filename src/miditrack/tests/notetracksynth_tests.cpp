/*
* Audacity: A Digital Audio Editor
*
* daw/main: checks that FluidSynth loads the bundled SoundFonts (.sf2 and .sf3) and that a MIDI
* track renders sound. Skipped when the SoundFonts aren't downloaded (.ai/soundfonts).
*/
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/NoteTrackSynth.h"
#include "au3-note-track/MidiTrackSound.h"
#include "allegro.h"

namespace {
std::string soundFont(const char* name)
{
    const std::filesystem::path p = std::filesystem::path(DAW_TEST_SOUNDFONT_DIR) / name;
    return std::filesystem::exists(p) ? p.string() : std::string();
}

std::shared_ptr<NoteTrack> trackWithChord()
{
    auto track = std::make_shared<NoteTrack>();
    Alg_seq& seq = track->GetSeq();
    seq.convert_to_seconds();
    int id = 0;
    for (float pitch : { 60.f, 64.f, 67.f }) {
        seq.add_event(seq.create_note(0.1, 0, id++, pitch, 100.f, 0.5), 0);
    }
    seq.set_dur(0.6);
    return track;
}

double rms(const std::vector<float>& v)
{
    double sum = 0;
    for (float x : v) {
        sum += double(x) * x;
    }
    return v.empty() ? 0 : std::sqrt(sum / v.size());
}
}

TEST(NoteTrackSynth, LoadsAllBundledSoundFonts)
{
    for (const char* name : { "GeneralUser-GS.sf2", "MuseScore_General.sf3", "FluidR3_GM.sf2", "TimGM6mb.sf2" }) {
        const std::string path = soundFont(name);
        if (path.empty()) {
            GTEST_SKIP() << name << " not downloaded";
        }
        const auto presets = notetracksynth::ListPresets(path);
        EXPECT_GE(presets.size(), 128u) << name;
        const bool hasDrums = std::any_of(presets.begin(), presets.end(), [](const auto& p) { return p.bank == 128; });
        EXPECT_TRUE(hasDrums) << name;
    }
}

TEST(NoteTrackSynth, RendersAChord)
{
    for (const char* name : { "GeneralUser-GS.sf2", "MuseScore_General.sf3" }) {
        const std::string path = soundFont(name);
        if (path.empty()) {
            GTEST_SKIP() << name << " not downloaded";
        }
        auto track = trackWithChord();
        auto seq = NoteTrackSynthSequence::Create(*track, path, 44100.0);
        ASSERT_TRUE(seq) << name;
        EXPECT_EQ(seq->NChannels(), 2u);

        // Before the notes: silence; during them: sound
        std::vector<float> left(4096), right(4096);
        float* bufs[] = { left.data(), right.data() };
        ASSERT_TRUE(seq->GetFloats(0, 2, bufs, 0, 2048));
        EXPECT_LT(rms(std::vector<float>(left.begin(), left.begin() + 2048)), 1e-4) << name;

        sampleCount pos = 2048;
        double loudest = 0;
        while (pos < 44100) { // read sequentially up to 1 s, like the mixer does
            ASSERT_TRUE(seq->GetFloats(0, 2, bufs, pos, 4096));
            loudest = std::max(loudest, rms(left));
            pos += 4096;
        }
        EXPECT_GT(loudest, 0.01) << name;
    }
}

TEST(NoteTrackSynth, DrumKitAndSeekStillRender)
{
    const std::string path = soundFont("GeneralUser-GS.sf2");
    if (path.empty()) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    auto track = trackWithChord();
    MidiTrackSound::Get(*track).bank = 128;
    auto seq = NoteTrackSynthSequence::Create(*track, path, 48000.0);
    ASSERT_TRUE(seq);

    // Jump into the middle of the notes (a seek): held notes are re-triggered
    std::vector<float> left(4096), right(4096);
    float* bufs[] = { left.data(), right.data() };
    ASSERT_TRUE(seq->GetFloats(0, 2, bufs, 48000 / 4, 4096));
    EXPECT_GT(rms(left) + rms(right), 0.001);
}

TEST(NoteTrackSynth, EmptyTrackIsSilentAndNoSoundFontMeansNoSequence)
{
    const std::string path = soundFont("GeneralUser-GS.sf2");
    if (!path.empty()) {
        auto empty = std::make_shared<NoteTrack>();
        auto seq = NoteTrackSynthSequence::Create(*empty, path, 44100.0);
        ASSERT_TRUE(seq);
        std::vector<float> left(1024), right(1024);
        float* bufs[] = { left.data(), right.data() };
        ASSERT_TRUE(seq->GetFloats(0, 2, bufs, 0, 1024));
        EXPECT_LT(rms(left), 1e-6);
    }
    auto track = trackWithChord();
    EXPECT_FALSE(NoteTrackSynthSequence::Create(*track, "", 44100.0));
    EXPECT_FALSE(NoteTrackSynthSequence::Create(*track, "C:/does/not/exist.sf2", 44100.0));
}

// daw/main: the optional sound packs built from sample libraries (ADR-0022): every preset plays,
// doesn't clip, and the held instruments keep sounding past their recordings (their loops work).
// Skipped when the packs haven't been built (.ai/soundpacks-out).
// daw/main (ADR-0025): every drum kit of the shipped synth kits and of the built drum packs is laid out on the
// General MIDI percussion keys, so drum patterns play the right sounds: kick, snare, hats, toms and crash
// all sound (and don't clip) at bank 128
TEST(NoteTrackSynth, DrumKitPresetsFillTheGeneralMidiKeys)
{
    std::vector<std::filesystem::path> files;
    for (const char* dir : { DAW_TEST_BUILTIN_SOUNDFONT_DIR, DAW_TEST_SOUNDPACK_DIR }) {
        if (!std::filesystem::exists(dir)) {
            continue;
        }
        for (const auto& file : std::filesystem::directory_iterator(dir)) {
            if (file.path().extension() == ".sf3") {
                files.push_back(file.path());
            }
        }
    }
    int kits = 0;
    for (const auto& file : files) {
        const std::string path = file.string();
        for (const auto& preset : notetracksynth::ListPresets(path)) {
            if (preset.bank != 128) {
                continue;
            }
            ++kits;
            for (float pitch : { 35.f, 36.f, 38.f, 42.f, 44.f, 46.f, 41.f, 45.f, 48.f, 49.f, 51.f }) {
                auto track = std::make_shared<NoteTrack>();
                Alg_seq& seq = track->GetSeq();
                seq.convert_to_seconds();
                seq.add_event(seq.create_note(0.0, 0, 0, pitch, 127.f, 0.25), 0);
                seq.set_dur(1.0);
                MidiTrackSound::Get(*track).bank = preset.bank;
                MidiTrackSound::Get(*track).program = preset.program;
                auto synth = NoteTrackSynthSequence::Create(*track, path, 44100.0);
                ASSERT_TRUE(synth) << path;
                std::vector<float> left(4410), right(4410);
                float* bufs[] = { left.data(), right.data() };
                double peak = 0, level = 0;
                for (int block = 0; block < 5; ++block) {
                    ASSERT_TRUE(synth->GetFloats(0, 2, bufs, sampleCount(block) * 4410, 4410));
                    for (size_t i = 0; i < left.size(); ++i) {
                        peak = std::max(peak, double(std::max(std::abs(left[i]), std::abs(right[i]))));
                    }
                    level = std::max(level, rms(left) + rms(right));
                }
                EXPECT_GT(level, 0.002) << preset.name << " has nothing on key " << pitch << " (" << path << ")";
                EXPECT_LT(peak, 0.999) << preset.name << " clips on key " << pitch << " (" << path << ")";
            }
        }
    }
    if (kits == 0) {
        GTEST_SKIP() << "no drum kits found";
    }
}

namespace {
//! Fundamental (Hz) by YIN (cumulative mean normalized difference); 0 if unclear
double yinHz(const std::vector<float>& x, double rate)
{
    const size_t W = 4096;
    const size_t maxTau = std::min<size_t>(size_t(rate / 30.0), x.size() - W - 2);
    if (x.size() < W * 2) {
        return 0;
    }
    std::vector<double> cmnd(maxTau + 2, 1.0);
    double running = 0;
    for (size_t tau = 1; tau <= maxTau + 1; ++tau) {
        double d = 0;
        for (size_t j = 0; j < W; ++j) {
            const double diff = double(x[j]) - x[j + tau];
            d += diff * diff;
        }
        running += d;
        cmnd[tau] = running > 0 ? d * tau / running : 1.0;
    }
    size_t tau = size_t(rate / 4500.0);
    while (tau < maxTau && cmnd[tau] >= 0.12) {
        ++tau;
    }
    if (tau >= maxTau) {
        tau = std::min_element(cmnd.begin() + 2, cmnd.begin() + maxTau) - cmnd.begin();
        if (cmnd[tau] > 0.4) {
            return 0;
        }
    }
    while (tau + 1 < maxTau && cmnd[tau + 1] < cmnd[tau]) {
        ++tau;
    }
    const double a = cmnd[tau - 1], b = cmnd[tau], c = cmnd[tau + 1];
    const double den = a - 2 * b + c;
    const double shift = std::abs(den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
    return rate / (double(tau) + shift);
}
}

// daw/main (ADR-0026): the shipped Synth Orchestra (original, odd synthesized instruments on the GM families): every
// preset sounds at the pitch of its key (the samples' pitch corrections point the right way), doesn't clip at
// full velocity, and held instruments keep sounding (their loops work)
TEST(NoteTrackSynth, SynthOrchestraPlaysInTuneCleanlyAndHeldNotesLoop)
{
    const std::filesystem::path file = std::filesystem::path(DAW_TEST_BUILTIN_SOUNDFONT_DIR) / "Synth-Orchestra.sf3";
    if (!std::filesystem::exists(file)) {
        GTEST_SKIP() << "no " << file.string();
    }
    const std::string path = file.string();
    const auto presets = notetracksynth::ListPresets(path);
    ASSERT_GE(presets.size(), 70u);
    const double rate = 44100.0;
    for (const auto& preset : presets) {
        ASSERT_NE(preset.bank, 128) << preset.name;
        const int program = preset.program;
        // the keys (0-7), guitars (24-31), plucked basses (32, 33, 36), Raindrop Pizzicato and Star Harp die away
        const bool decays = program < 8 || (program >= 24 && program <= 33) || program == 36 || program == 45
                            || program == 46;
        const bool low = (program >= 32 && program <= 39) || program == 42 || program == 43 || program == 58
                         || program == 67 || program == 70;
        for (float pitch : { low ? 43.f : program == 72 ? 84.f : 62.f, low ? 55.f : program == 72 ? 93.f : 74.f }) {
            auto track = std::make_shared<NoteTrack>();
            Alg_seq& seq = track->GetSeq();
            seq.convert_to_seconds();
            seq.add_event(seq.create_note(0.0, 0, 0, pitch, 127.f, 6.0), 0);
            seq.set_dur(6.5);
            MidiTrackSound::Get(*track).bank = preset.bank;
            MidiTrackSound::Get(*track).program = preset.program;
            auto synth = NoteTrackSynthSequence::Create(*track, path, rate);
            ASSERT_TRUE(synth);
            std::vector<float> left(4410), right(4410), mono;
            float* bufs[] = { left.data(), right.data() };
            double peak = 0, firstSecond = 0, late = 0;
            for (int block = 0; block < 60; ++block) {
                ASSERT_TRUE(synth->GetFloats(0, 2, bufs, sampleCount(block) * 4410, 4410));
                for (size_t i = 0; i < left.size(); ++i) {
                    peak = std::max(peak, double(std::max(std::abs(left[i]), std::abs(right[i]))));
                    if (decays ? (block >= 1 && block < 5) : (block >= 6 && block < 12)) { // plucks die away early
                        mono.push_back(left[i] + right[i]);
                    }
                }
                const double level = rms(left) + rms(right);
                if (block < 10) {
                    firstSecond = std::max(firstSecond, level);
                } else if (block >= 50) {
                    late = std::max(late, level);
                }
            }
            EXPECT_GT(firstSecond, 0.005) << preset.name << " is silent at " << pitch;
            EXPECT_LT(peak, 0.999) << preset.name << " clips at " << pitch;
            if (!decays) {
                EXPECT_GT(late, firstSecond * 0.1) << preset.name << " fades out while held at " << pitch;
            }
            // The median pitch over several windows (vibrato, warble and chorus average out), as a pitch class:
            // some of these instruments repeat an octave or two below their key (drones, sub octaves, ring mod)
            std::vector<double> offs;
            for (size_t at = 0; at + 9000 < mono.size(); at += 2205) {
                const double hz = yinHz(std::vector<float>(mono.begin() + at, mono.begin() + at + 9000), rate);
                if (hz > 0) {
                    double off = 1200.0 * std::log2(hz / (440.0 * std::pow(2.0, (pitch - 69.0) / 12.0)));
                    offs.push_back(off - 1200.0 * std::round(off / 1200.0));
                }
            }
            if (offs.size() < 3) {
                ADD_FAILURE() << preset.name << " has no clear pitch at " << pitch;
                continue;
            }
            std::nth_element(offs.begin(), offs.begin() + offs.size() / 2, offs.end());
            EXPECT_LT(std::abs(offs[offs.size() / 2]), 30.0)
                << preset.name << " at " << pitch << " is " << offs[offs.size() / 2] << " cents off";
        }
    }
}

TEST(NoteTrackSynth, SoundPackPresetsPlayCleanlyAndHeldOnesLoop)
{
    const std::filesystem::path dir(DAW_TEST_SOUNDPACK_DIR);
    if (!std::filesystem::exists(dir)) {
        GTEST_SKIP() << "no sound packs built";
    }
    const char* held[] = { "Violin", "Viola", "Cello", "Contrabass", "String Section", "Slow Strings", "Tremolo", "Flute",
                           "Piccolo", "Oboe", "Clarinet", "Bassoon", "Horn", "Trumpet", "Trombone", "Tuba", "Brass",
                           "Organ", "Harmonica", "Ocarina", "Recorder", "Sax", "Bowed", "Wine" };
    int checked = 0;
    for (const auto& file : std::filesystem::directory_iterator(dir)) {
        if (file.path().extension() != ".sf3") {
            continue;
        }
        const std::string path = file.path().string();
        const auto presets = notetracksynth::ListPresets(path);
        ASSERT_FALSE(presets.empty()) << path;
        for (const auto& preset : presets) {
            const bool isHeld = std::any_of(std::begin(held), std::end(held), [&](const char* h) {
                return preset.name.find(h) != std::string::npos;
            }) && preset.name.find("Pizz") == std::string::npos && preset.name.find("Spiccato") == std::string::npos;
            bool sounded = false;
            for (float pitch : { 60.f, 72.f, 48.f, 84.f, 36.f, 96.f }) {
                auto track = std::make_shared<NoteTrack>();
                Alg_seq& seq = track->GetSeq();
                seq.convert_to_seconds();
                seq.add_event(seq.create_note(0.0, 0, 0, pitch, 100.f, 6.0), 0);
                seq.set_dur(6.5);
                MidiTrackSound::Get(*track).bank = preset.bank;
                MidiTrackSound::Get(*track).program = preset.program;
                auto synth = NoteTrackSynthSequence::Create(*track, path, 44100.0);
                ASSERT_TRUE(synth) << path;
                std::vector<float> left(4410), right(4410);
                float* bufs[] = { left.data(), right.data() };
                double peak = 0, firstSecond = 0, late = 0;
                for (int block = 0; block < 60; ++block) { // 6 s in 0.1 s blocks
                    ASSERT_TRUE(synth->GetFloats(0, 2, bufs, sampleCount(block) * 4410, 4410));
                    for (size_t i = 0; i < left.size(); ++i) {
                        peak = std::max(peak, double(std::max(std::abs(left[i]), std::abs(right[i]))));
                    }
                    const double level = rms(left) + rms(right);
                    if (block < 10) {
                        firstSecond = std::max(firstSecond, level);
                    } else if (block >= 50) {
                        late = std::max(late, level);
                    }
                }
                if (firstSecond < 0.002) {
                    continue; // outside this preset's range: try another note
                }
                sounded = true;
                EXPECT_LT(peak, 0.999) << preset.name << " clips at pitch " << pitch << " (" << path << ")";
                if (isHeld) {
                    EXPECT_GT(late, firstSecond * 0.05) << preset.name << " fades out while held (no loop?) at pitch " << pitch;
                }
                ++checked;
                break;
            }
            EXPECT_TRUE(sounded) << preset.name << " is silent (" << path << ")";
        }
    }
    if (checked == 0) {
        GTEST_SKIP() << "no .sf3 packs in " << dir.string();
    }
}
