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
