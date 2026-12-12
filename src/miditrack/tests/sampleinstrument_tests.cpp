/*
* Audacity: A Digital Audio Editor
*
* daw/main: tests for "Make MIDI instrument from audio": slicing, pitch detection, and the SF2
* it writes, played back through FluidSynth.
*/
#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>

#include <fluidsynth.h>

#include "miditrack/samplertypes.h"
#include "miditrack/internal/sampler/sampleinstrumentbuilder.h"
#include "miditrack/internal/sampler/samplesource.h"
#include "miditrack/internal/gameexport/soundfontsubset.h"

using namespace au::miditrack;
using namespace au::miditrack::sampler;

namespace {
constexpr double RATE = 44100.0;
constexpr double PI = 3.14159265358979323846;

std::vector<float> sine(double hz, double seconds, float amp = 0.5f)
{
    std::vector<float> out(static_cast<size_t>(seconds * RATE));
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = amp * static_cast<float>(std::sin(2.0 * PI * hz * static_cast<double>(i) / RATE));
    }
    return out;
}

SampleAudio mono(std::vector<float> pcm)
{
    SampleAudio a;
    a.rate = RATE;
    a.channels = { std::move(pcm) };
    return a;
}

//! Four 0.25 s tones, each separated by a burst of silence then a sharp attack
SampleAudio fourTones()
{
    std::vector<float> pcm;
    for (const double hz : { 220.0, 330.0, 440.0, 660.0 }) {
        auto t = sine(hz, 0.25);
        pcm.insert(pcm.end(), t.begin(), t.end());
    }
    return mono(pcm);
}

std::string writeTemp(const std::vector<uint8_t>& bytes, const std::string& name)
{
    const auto path = std::filesystem::temp_directory_path() / name;
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return path.string();
}

//! Plays `key` for `seconds` with FluidSynth and returns the left channel
std::vector<float> render(const std::string& sf2, int key, double seconds)
{
    std::vector<float> out;
    fluid_settings_t* settings = new_fluid_settings();
    fluid_settings_setnum(settings, "synth.sample-rate", RATE);
    fluid_settings_setint(settings, "synth.reverb.active", 0);
    fluid_settings_setint(settings, "synth.chorus.active", 0);
    fluid_synth_t* synth = new_fluid_synth(settings);
    if (fluid_synth_sfload(synth, sf2.c_str(), 1) != FLUID_FAILED) {
        fluid_synth_program_select(synth, 0, 1, 0, 0);
        fluid_synth_noteon(synth, 0, key, 127);
        const size_t frames = static_cast<size_t>(seconds * RATE);
        out.resize(frames);
        std::vector<float> right(frames);
        fluid_synth_write_float(synth, static_cast<int>(frames), out.data(), 0, 1, right.data(), 0, 1);
    }
    delete_fluid_synth(synth);
    delete_fluid_settings(settings);
    return out;
}

double rms(const std::vector<float>& x, size_t from, size_t to)
{
    double s = 0;
    for (size_t i = from; i < to && i < x.size(); ++i) {
        s += x[i] * x[i];
    }
    return to > from ? std::sqrt(s / static_cast<double>(to - from)) : 0.0;
}
}

TEST(SampleInstrument, DetectsThePitchOfATone)
{
    for (const double hz : { 82.41, 220.0, 440.0, 987.77 }) {
        const auto found = detectPitch(sine(hz, 0.5), RATE);
        ASSERT_TRUE(found.has_value()) << hz;
        EXPECT_NEAR(*found, hz, hz * 0.01) << hz;
    }
    EXPECT_EQ(frequencyToKey(440.0), 69);
    EXPECT_EQ(frequencyToKey(261.63), 60);
}

TEST(SampleInstrument, NoiseHasNoPitch)
{
    std::vector<float> noise(22050);
    uint32_t state = 12345;
    for (float& s : noise) {
        state = state * 1664525u + 1013904223u;
        s = static_cast<float>((state >> 8) & 0xFFFF) / 32768.0f - 1.0f;
    }
    EXPECT_FALSE(detectPitch(noise, RATE).has_value());
}

TEST(SampleInstrument, FindsTheTransients)
{
    // Four clicks of decaying noise 0.3 s apart, in silence
    std::vector<float> pcm(static_cast<size_t>(1.2 * RATE), 0.0f);
    uint32_t state = 1;
    for (int hit = 0; hit < 4; ++hit) {
        const size_t at = static_cast<size_t>((0.05 + 0.3 * hit) * RATE);
        for (size_t i = 0; i < 4000; ++i) {
            state = state * 1664525u + 1013904223u;
            const float n = static_cast<float>((state >> 8) & 0xFFFF) / 32768.0f - 1.0f;
            pcm[at + i] = n * 0.8f * std::exp(-static_cast<float>(i) / 800.0f);
        }
    }
    const auto onsets = detectTransients(pcm, RATE, 0.5);
    ASSERT_EQ(onsets.size(), 4u); // each hit; the silence before the first isn't a slice of its own
    for (int hit = 0; hit < 4; ++hit) {
        EXPECT_NEAR(static_cast<double>(onsets[hit]) / RATE, 0.05 + 0.3 * hit, 0.012) << hit;
    }

    // Sound right from the start keeps a slice at 0
    std::vector<float> loudStart = pcm;
    for (size_t i = 0; i < 2000; ++i) {
        loudStart[i] = 0.3f * static_cast<float>(std::sin(i * 0.05));
    }
    const auto withStart = detectTransients(loudStart, RATE, 0.5);
    ASSERT_FALSE(withStart.empty());
    EXPECT_EQ(withStart.front(), 0u);
}

TEST(SampleInstrument, SlicesEquallyAndOnTheBeatGrid)
{
    const SampleAudio audio = fourTones(); // 1 s
    SampleInstrumentSettings s;
    s.mode = SampleMode::Sliced;
    s.sliceMethod = SliceMethod::EqualParts;
    s.sliceCount = 4;
    EXPECT_EQ(sliceStarts(audio, s), (std::vector<size_t> { 0, 11025, 22050, 33075 }));

    s.sliceMethod = SliceMethod::BeatGrid;
    s.tempo = 120.0;  // a quarter note = 0.5 s
    s.gridBeats = 0.5; // eighths: 0.25 s
    EXPECT_EQ(sliceStarts(audio, s).size(), 4u);

    // Never more slices than keys above the first one
    s.sliceMethod = SliceMethod::EqualParts;
    s.sliceCount = 64;
    s.firstKey = 120;
    EXPECT_EQ(sliceStarts(audio, s).size(), 8u);
}

TEST(SampleInstrument, SafeFileNames)
{
    EXPECT_EQ(safeFileName("My: cool/sample?", "x"), "My  cool sample");
    EXPECT_EQ(safeFileName("  ..  ", "Sample"), "Sample");
    EXPECT_EQ(safeFileName("con", "x"), "con_");
    EXPECT_EQ(familyForSampleFolder("drum kits"), InstrumentFamily::DrumKits);
    EXPECT_FALSE(familyForSampleFolder("My Vocals").has_value());
    EXPECT_EQ(sampleCategoryFolders().size(), static_cast<size_t>(INSTRUMENT_FAMILY_COUNT));
    EXPECT_EQ(midiNoteName(60), "C4");
    EXPECT_EQ(midiNoteName(37), "C#2");
}

TEST(SampleInstrument, PitchedInstrumentPlaysAnOctaveUp)
{
    SampleInstrumentSettings s;
    s.name = "Test tone";
    s.mode = SampleMode::Pitched;
    s.rootKey = -1; // detect
    const BuildResult r = buildInstrument(mono(sine(440.0, 1.0)), s);
    ASSERT_FALSE(r.sf2.empty()) << r.error;
    EXPECT_TRUE(r.rootDetected);
    EXPECT_EQ(r.rootKey, 69);

    // The file is a valid SoundFont with one preset
    std::string error;
    const auto parsed = gameexport::SoundFontFile::parse(r.sf2, &error);
    ASSERT_TRUE(parsed) << error;
    ASSERT_EQ(parsed->presets().size(), 1u);
    EXPECT_EQ(parsed->presets()[0].name, "Test tone");

    const std::string path = writeTemp(r.sf2, "daw-sampler-pitched.sf2");
    const auto played = render(path, 81, 0.5); // an octave above the root
    ASSERT_FALSE(played.empty());
    const std::vector<float> steady(played.begin() + 4410, played.begin() + 4410 + 8820);
    const auto hz = detectPitch(steady, RATE);
    ASSERT_TRUE(hz.has_value());
    EXPECT_NEAR(*hz, 880.0, 10.0);
    std::filesystem::remove(path);
}

TEST(SampleInstrument, LoopedInstrumentKeepsSounding)
{
    SampleInstrumentSettings s;
    s.name = "Loop";
    s.rootKey = 69;
    s.loop = true;
    s.loopStart = 0.5;
    const BuildResult r = buildInstrument(mono(sine(440.0, 0.3)), s);
    ASSERT_FALSE(r.sf2.empty());
    const std::string path = writeTemp(r.sf2, "daw-sampler-loop.sf2");
    const auto played = render(path, 69, 1.5); // five times longer than the sample
    ASSERT_FALSE(played.empty());
    EXPECT_GT(rms(played, static_cast<size_t>(1.2 * RATE), static_cast<size_t>(1.4 * RATE)), 0.02);
    std::filesystem::remove(path);
}

TEST(SampleInstrument, SlicedInstrumentPlaysEachPartOnItsOwnKey)
{
    for (const SliceEnd end : { SliceEnd::NextSlice, SliceEnd::EndOfSound }) {
        SampleInstrumentSettings s;
        s.name = "Chops";
        s.mode = SampleMode::Sliced;
        s.sliceMethod = SliceMethod::EqualParts;
        s.sliceCount = 4;
        s.firstKey = 36;
        s.sliceEnd = end;
        const BuildResult r = buildInstrument(fourTones(), s);
        ASSERT_FALSE(r.sf2.empty()) << r.error;
        ASSERT_EQ(r.slices.size(), 4u);
        ASSERT_TRUE(gameexport::SoundFontFile::parse(r.sf2));

        const std::string path = writeTemp(r.sf2, "daw-sampler-sliced.sf2");
        const double expected[] = { 220.0, 330.0, 440.0, 660.0 };
        for (int i = 0; i < 4; ++i) {
            const auto played = render(path, 36 + i, 0.2);
            ASSERT_FALSE(played.empty());
            const std::vector<float> part(played.begin() + 441, played.begin() + 441 + 4410);
            const auto hz = detectPitch(part, RATE);
            ASSERT_TRUE(hz.has_value()) << i;
            EXPECT_NEAR(*hz, expected[i], expected[i] * 0.02) << "slice " << i << " end mode " << static_cast<int>(end);
        }
        // A key above the slices is silent
        const auto above = render(path, 40, 0.1);
        EXPECT_LT(rms(above, 0, above.size()), 1e-4);
        std::filesystem::remove(path);
    }
}

TEST(SampleInstrument, KeepsStereoAndRejectsEmptyAudio)
{
    SampleAudio stereo;
    stereo.rate = RATE;
    stereo.channels = { sine(440.0, 0.5), sine(440.0, 0.5, 0.1f) };
    SampleInstrumentSettings s;
    s.name = "Stereo";
    s.rootKey = 69;
    const BuildResult r = buildInstrument(stereo, s);
    ASSERT_FALSE(r.sf2.empty());
    const auto parsed = gameexport::SoundFontFile::parse(r.sf2);
    ASSERT_TRUE(parsed);
    ASSERT_EQ(parsed->shdr.size(), 3u); // L, R, terminal
    EXPECT_EQ(parsed->shdr[0].sampleType, 4);
    EXPECT_EQ(parsed->shdr[1].sampleType, 2);

    s.stereo = false;
    const auto monoParsed = gameexport::SoundFontFile::parse(buildInstrument(stereo, s).sf2);
    ASSERT_TRUE(monoParsed);
    EXPECT_EQ(monoParsed->shdr.size(), 2u);

    EXPECT_TRUE(buildInstrument(SampleAudio {}, s).sf2.empty());
}

TEST(SampleInstrument, VolumeChangesThePeakByItsDecibels)
{
    SampleAudio audio;
    audio.rate = 44100.0;
    audio.channels = { std::vector<float>(4410, 0.0f) };
    for (size_t i = 0; i < audio.channels[0].size(); ++i) {
        audio.channels[0][i] = 0.25f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 440.0 * static_cast<double>(i) / audio.rate));
    }
    SampleInstrumentSettings settings;
    settings.normalize = false;
    EXPECT_NEAR(peakDb(prepareAudio(audio, settings)), 20.0 * std::log10(0.25), 0.05);
    settings.gainDb = -6.0;
    EXPECT_NEAR(peakDb(prepareAudio(audio, settings)), 20.0 * std::log10(0.25) - 6.0, 0.05);
    // Normalizing first, then the volume: -1 dB peak plus 3 dB
    settings.normalize = true;
    settings.gainDb = 3.0;
    EXPECT_NEAR(peakDb(prepareAudio(audio, settings)), 2.0, 0.05);
    // Out-of-range values are limited
    settings.gainDb = 100.0;
    EXPECT_NEAR(peakDb(prepareAudio(audio, settings)), -1.0 + MAX_GAIN_DB, 0.05);
    EXPECT_LT(peakDb(SampleAudio {}), -100.0);
}

TEST(SampleInstrument, SavedSourceAudioRoundTripsExactly)
{
    SampleAudio audio;
    audio.rate = 48000.0;
    audio.channels = { { 0.0f, 0.5f, -1.0f, 0.123456f, 2.0f }, { -0.25f, 0.0f, 1.0f, -0.5f, 0.75f } };
    const SampleAudio back = decodeWav(encodeWav(audio));
    EXPECT_EQ(back.rate, 48000.0);
    ASSERT_EQ(back.channels.size(), 2u);
    EXPECT_EQ(back.channels, audio.channels); // 32-bit float: bit-exact, values above 1 kept

    SampleAudio mono;
    mono.channels = { { 0.1f, 0.2f } };
    EXPECT_EQ(decodeWav(encodeWav(mono)).channels, mono.channels);
    EXPECT_EQ(decodeWav({ 1, 2, 3 }).frames(), 0u);
}

TEST(SampleInstrument, SavedSettingsRoundTrip)
{
    SampleInstrumentSettings s;
    s.name = "Vocal chop âheyâ";
    s.category = "My chops";
    s.mode = SampleMode::Sliced;
    s.sliceMethod = SliceMethod::Transients;
    s.sliceCount = 24;
    s.sensitivity = 0.8;
    s.firstKey = 48;
    s.sliceEnd = SliceEnd::EndOfSound;
    s.oneShot = false;
    s.gainDb = -4.5;
    s.normalize = false;
    s.stereo = false;
    s.rootKey = 57;
    s.loop = true;
    s.loopStart = 0.3;
    s.releaseSeconds = 0.6;
    const auto back = settingsFromJson(settingsToJson(s));
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(back->name, s.name);
    EXPECT_EQ(back->category, s.category);
    EXPECT_EQ(back->mode, s.mode);
    EXPECT_EQ(back->sliceMethod, s.sliceMethod);
    EXPECT_EQ(back->sliceCount, 24);
    EXPECT_DOUBLE_EQ(back->sensitivity, 0.8);
    EXPECT_EQ(back->firstKey, 48);
    EXPECT_EQ(back->sliceEnd, SliceEnd::EndOfSound);
    EXPECT_FALSE(back->oneShot);
    EXPECT_DOUBLE_EQ(back->gainDb, -4.5);
    EXPECT_FALSE(back->normalize);
    EXPECT_FALSE(back->stereo);
    EXPECT_EQ(back->rootKey, 57);
    EXPECT_TRUE(back->loop);
    EXPECT_DOUBLE_EQ(back->loopStart, 0.3);
    EXPECT_DOUBLE_EQ(back->releaseSeconds, 0.6);
    EXPECT_FALSE(settingsFromJson("not json").has_value());
    EXPECT_FALSE(settingsFromJson("{}").has_value()); // no version
}
