/*
* Audacity: A Digital Audio Editor
*
* daw/main: the game-engine music export (.mid + trimmed .sf2 + manifest).
* The key check: FluidSynth's own MIDI file player renders the exported .mid with the trimmed
* SoundFont the same as with the full original SoundFont. The SoundFont parts skip when the
* SoundFonts aren't downloaded.
*/
#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>

#include <fluidsynth.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "au3-note-track/MidiLoopRegions.h"
#include "au3-note-track/MidiTrackSound.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/NoteTrackSynth.h"
#include "au3-numeric-formats/ProjectTimeSignature.h"
#include "au3-project/Project.h"
#include "au3-time-frequency-selection/ViewInfo.h"
#include "au3-track/Track.h"
#include "allegro.h"

#include "miditrack/internal/gameexport/gamemusicpackage.h"
#include "miditrack/internal/gameexport/smfwriter.h"
#include "miditrack/internal/gameexport/soundfontsubset.h"
#include "miditrack/internal/gameexport/vorbisencoder.h"

using namespace au::miditrack::gameexport;
namespace fs = std::filesystem;

namespace {
fs::path soundFontPath(const char* name)
{
    return fs::path(DAW_TEST_SOUNDFONT_DIR) / name;
}

bool haveSoundFont(const char* name)
{
    return fs::exists(soundFontPath(name));
}

fs::path tempDir(const char* name)
{
    const fs::path dir = fs::temp_directory_path() / "daw-gamemusic-tests" / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

std::string u8(const fs::path& p)
{
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

NoteTrack* addTrack(AudacityProject& project, const std::string& name, const std::string& soundFont, int bank, int program,
                    std::initializer_list<int> pitches, double start = 0.1, double step = 0.25)
{
    auto* track = TrackList::Get(project).Add(std::make_shared<NoteTrack>());
    track->SetName(wxString::FromUTF8(name));
    auto& sound = MidiTrackSound::Get(*track);
    sound.soundFont = soundFont;
    sound.bank = bank;
    sound.program = program;
    Alg_seq& seq = track->GetSeq();
    seq.convert_to_seconds();
    int id = 0;
    double t = start;
    for (int pitch : pitches) {
        seq.add_event(seq.create_note(t, 0, id++, static_cast<float>(pitch), 100.f, step * 0.9), 0);
        t += step;
    }
    seq.set_dur(t + 0.5);
    return track;
}

GameMusicEnvironment testEnvironment()
{
    GameMusicEnvironment env;
    env.resolveSoundFont = [](const std::string& stored) { return stored; };
    env.vorbisDecoder = notetracksynth::DecodeVorbis;
    env.vorbisEncoder = [](const int16_t* pcm, size_t count, uint32_t rate, std::vector<uint8_t>& out) {
        return encodeVorbis(pcm, count, rate, out);
    };
    env.generator = "Audacity tests";
    return env;
}

//! Renders a MIDI file with FluidSynth's file player (the way a game engine using FluidSynth would)
std::vector<float> renderMidi(const std::string& midPath, const std::string& soundFont, double seconds)
{
    notetracksynth::ListPresets(soundFont); // registers the .sf3 (Vorbis) decoder with FluidSynth
    fluid_settings_t* settings = new_fluid_settings();
    fluid_settings_setnum(settings, "synth.sample-rate", 44100.0);
    fluid_settings_setint(settings, "synth.reverb.active", 0);
    fluid_settings_setint(settings, "synth.chorus.active", 0);
    fluid_settings_setstr(settings, "player.timing-source", "sample"); // advance with rendering, not the clock
    fluid_synth_t* synth = new_fluid_synth(settings);
    std::vector<float> out;
    if (fluid_synth_sfload(synth, soundFont.c_str(), 1) != FLUID_FAILED) {
        fluid_player_t* player = new_fluid_player(synth);
        fluid_player_add(player, midPath.c_str());
        fluid_player_play(player);
        const size_t total = static_cast<size_t>(seconds * 44100.0);
        std::vector<float> left(512), right(512);
        while (out.size() < total * 2) {
            fluid_synth_write_float(synth, 512, left.data(), 0, 1, right.data(), 0, 1);
            for (size_t i = 0; i < 512; ++i) {
                out.push_back(left[i]);
                out.push_back(right[i]);
            }
        }
        fluid_player_stop(player);
        delete_fluid_player(player);
    }
    delete_fluid_synth(synth);
    delete_fluid_settings(settings);
    return out;
}

double rms(const std::vector<float>& v)
{
    double sum = 0.0;
    for (float x : v) {
        sum += static_cast<double>(x) * x;
    }
    return v.empty() ? 0.0 : std::sqrt(sum / static_cast<double>(v.size()));
}

double rmsDifference(const std::vector<float>& a, const std::vector<float>& b)
{
    const size_t n = std::min(a.size(), b.size());
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double d = static_cast<double>(a[i]) - b[i];
        sum += d * d;
    }
    return n ? std::sqrt(sum / static_cast<double>(n)) : 0.0;
}

QJsonObject readManifest(const fs::path& path)
{
    QFile file(QString::fromStdString(u8(path)));
    EXPECT_TRUE(file.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(file.readAll()).object();
}
}

// --- Standard MIDI File writer -------------------------------------------------------------------

TEST(GameMusicSmf, HeaderTracksAndVariableLengthDeltas)
{
    SmfTrack conductor;
    conductor.tempo(0, 120.0);
    SmfTrack notes;
    notes.noteOn(200, 0, 60, 100);
    notes.noteOff(200, 0, 60); // same tick: the note-off must come first
    notes.endAt(1000);
    const auto bytes = writeSmf({ conductor, notes }, 480);

    ASSERT_GE(bytes.size(), 14u);
    EXPECT_EQ(std::string(bytes.begin(), bytes.begin() + 4), "MThd");
    EXPECT_EQ(bytes[9], 1);   // format 1
    EXPECT_EQ(bytes[11], 2);  // two tracks
    EXPECT_EQ((bytes[12] << 8) | bytes[13], 480);

    // Conductor: delta 0, FF 51 03 07 A1 20 (500000 us per quarter = 120 BPM), end of track
    const std::vector<uint8_t> tempo { 0x00, 0xFF, 0x51, 0x03, 0x07, 0xA1, 0x20 };
    EXPECT_TRUE(std::search(bytes.begin(), bytes.end(), tempo.begin(), tempo.end()) != bytes.end());
    // Notes: 200 = 0x81 0x48 as a variable-length delta, note-off before note-on, end at tick 1000 (800 later = 0x86 0x20)
    const std::vector<uint8_t> track { 0x81, 0x48, 0x80, 60, 64, 0x00, 0x90, 60, 100, 0x86, 0x20, 0xFF, 0x2F, 0x00 };
    EXPECT_TRUE(std::search(bytes.begin(), bytes.end(), track.begin(), track.end()) != bytes.end());
}

TEST(GameMusicSmf, KeySignatures)
{
    EXPECT_EQ(keySignatureSharps(0, false), 0);   // C major
    EXPECT_EQ(keySignatureSharps(9, true), 0);    // A minor
    EXPECT_EQ(keySignatureSharps(7, false), 1);   // G major
    EXPECT_EQ(keySignatureSharps(5, false), -1);  // F major
    EXPECT_EQ(keySignatureSharps(2, true), -1);   // D minor
    EXPECT_EQ(keySignatureSharps(4, true), 1);    // E minor
    EXPECT_EQ(keySignatureSharps(-1, false), 0);  // no key
}

// --- SoundFont subset ------------------------------------------------------------------------------

TEST(GameMusicSoundFont, SubsetKeepsOnlyChosenPresets)
{
    if (!haveSoundFont("GeneralUser-GS.sf2")) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    std::string error;
    auto font = SoundFontFile::load(u8(soundFontPath("GeneralUser-GS.sf2")), &error);
    ASSERT_TRUE(font) << error;
    EXPECT_FALSE(font->isSf3());
    EXPECT_GT(font->presets().size(), 100u);

    const auto piano = font->resolvePreset(0, 0);
    const auto drums = font->resolvePreset(128, 0);
    ASSERT_TRUE(piano && drums);

    SoundFontSubsetBuilder builder;
    builder.addPreset(font, *piano, 0, 0);
    builder.addPreset(font, *drums, 128, 0);
    builder.setInfo("INAM", "Test subset");
    const auto bytes = builder.build(&error);
    ASSERT_FALSE(bytes.empty()) << error;
    EXPECT_LT(bytes.size(), fs::file_size(soundFontPath("GeneralUser-GS.sf2")));

    auto subset = SoundFontFile::parse(bytes, &error);
    ASSERT_TRUE(subset) << error;
    ASSERT_EQ(subset->presets().size(), 2u);
    EXPECT_EQ(subset->presets()[0].bank, 0);
    EXPECT_EQ(subset->presets()[1].bank, 128);
    EXPECT_EQ(subset->presets()[0].name, font->presets()[*piano].name);
    EXPECT_EQ(subset->infoValue("INAM"), "Test subset");
}

TEST(GameMusicSoundFont, Sf3SourceBecomesPlainSf2)
{
    if (!haveSoundFont("MuseScore_General.sf3")) {
        GTEST_SKIP() << "MuseScore_General.sf3 not downloaded";
    }
    std::string error;
    auto font = SoundFontFile::load(u8(soundFontPath("MuseScore_General.sf3")), &error);
    ASSERT_TRUE(font) << error;
    EXPECT_TRUE(font->isSf3());
    const auto strings = font->resolvePreset(0, 48);
    ASSERT_TRUE(strings);

    SoundFontSubsetBuilder builder(notetracksynth::DecodeVorbis);
    builder.addPreset(font, *strings, 0, 48);
    const auto bytes = builder.build(&error);
    ASSERT_FALSE(bytes.empty()) << error;
    auto subset = SoundFontFile::parse(bytes, &error);
    ASSERT_TRUE(subset) << error;
    EXPECT_FALSE(subset->isSf3());
    for (size_t i = 0; i + 1 < subset->shdr.size(); ++i) {
        EXPECT_EQ(subset->shdr[i].sampleType & 0x10, 0) << "sample " << i << " still marked compressed";
    }

    // Without a decoder, SF3 can't be converted
    SoundFontSubsetBuilder noDecoder;
    noDecoder.addPreset(font, *strings, 0, 48);
    EXPECT_TRUE(noDecoder.build(&error).empty());
}

TEST(GameMusicSoundFont, RejectsNonSoundFonts)
{
    std::string error;
    EXPECT_FALSE(SoundFontFile::parse({ 'R', 'I', 'F', 'F', 4, 0, 0, 0, 'W', 'A', 'V', 'E' }, &error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(SoundFontFile::parse({}, &error));
}

// --- The whole package -----------------------------------------------------------------------------

TEST(GameMusicPackage, PlaysTheSameWithTheTrimmedSoundFont)
{
    if (!haveSoundFont("GeneralUser-GS.sf2")) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    const std::string sf = u8(soundFontPath("GeneralUser-GS.sf2"));
    auto project = AudacityProject::Create();
    ProjectTimeSignature::Get(*project).SetTempo(100.0);
    addTrack(*project, "Keys", sf, 0, 0, { 60, 64, 67, 72 });
    addTrack(*project, "Bass", sf, 0, 33, { 36, 43, 36, 43 });
    NoteTrack* drums = addTrack(*project, "Drums", sf, 128, 0, { 36, 42, 38, 42 });
    MidiTrackSound::Get(*drums).pan = -0.5f;

    const fs::path dir = tempDir("same-sound");
    const fs::path mid = dir / "song.mid";
    const auto result = exportGameMusic(*project, u8(mid), 0.0, 2.0, false, {}, testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_TRUE(fs::exists(mid));
    ASSERT_TRUE(fs::exists(dir / "song.sf2"));
    EXPECT_TRUE(fs::exists(dir / "song.json"));
    EXPECT_TRUE(fs::exists(dir / "song.soundfont-license.txt"));

    // Much smaller than the full SoundFont
    EXPECT_LT(fs::file_size(dir / "song.sf2") * 4, fs::file_size(soundFontPath("GeneralUser-GS.sf2")));

    // The trimmed SoundFont has exactly the three instruments
    std::string error;
    auto trimmed = SoundFontFile::load(u8(dir / "song.sf2"), &error);
    ASSERT_TRUE(trimmed) << error;
    EXPECT_EQ(trimmed->presets().size(), 3u);

    const auto full = renderMidi(u8(mid), sf, 2.5);
    const auto small = renderMidi(u8(mid), u8(dir / "song.sf2"), 2.5);
    ASSERT_FALSE(full.empty());
    ASSERT_FALSE(small.empty());
    EXPECT_GT(rms(full), 0.005) << "the exported MIDI should make sound";
    EXPECT_LT(rmsDifference(full, small), rms(full) * 0.01) << "the trimmed SoundFont should sound like the original";

    const QJsonObject manifest = readManifest(dir / "song.json");
    EXPECT_EQ(manifest["midi"].toString(), "song.mid");
    EXPECT_EQ(manifest["soundFont"].toString(), "song.sf2");
    EXPECT_DOUBLE_EQ(manifest["tempoBpm"].toDouble(), 100.0);
    const QJsonArray channels = manifest["channels"].toArray();
    ASSERT_EQ(channels.size(), 3);
    EXPECT_EQ(channels[0].toObject()["channel"].toInt(), 1);
    EXPECT_EQ(channels[1].toObject()["channel"].toInt(), 2);
    EXPECT_EQ(channels[1].toObject()["program"].toInt(), 33);
    EXPECT_EQ(channels[2].toObject()["channel"].toInt(), 10); // General MIDI drums
    EXPECT_TRUE(channels[2].toObject()["drums"].toBool());
}

TEST(GameMusicPackage, Sf3InstrumentsPlayTheSameAfterDecoding)
{
    if (!haveSoundFont("MuseScore_General.sf3")) {
        GTEST_SKIP() << "MuseScore_General.sf3 not downloaded";
    }
    const std::string sf = u8(soundFontPath("MuseScore_General.sf3"));
    auto project = AudacityProject::Create();
    addTrack(*project, "Strings", sf, 0, 48, { 55, 59, 62, 67 }, 0.1, 0.4);

    const fs::path dir = tempDir("sf3");
    const fs::path mid = dir / "strings.mid";
    const auto result = exportGameMusic(*project, u8(mid), 0.0, 2.0, false, {}, testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;

    const auto full = renderMidi(u8(mid), sf, 2.5);
    const auto small = renderMidi(u8(mid), u8(dir / "strings.sf2"), 2.5);
    EXPECT_GT(rms(full), 0.005);
    EXPECT_LT(rmsDifference(full, small), rms(full) * 0.01);
}

TEST(GameMusicPackage, InstrumentsFromTwoSoundFontsGetDistinctBanks)
{
    if (!haveSoundFont("GeneralUser-GS.sf2") || !haveSoundFont("TimGM6mb.sf2")) {
        GTEST_SKIP() << "SoundFonts not downloaded";
    }
    auto project = AudacityProject::Create();
    addTrack(*project, "Piano A", u8(soundFontPath("GeneralUser-GS.sf2")), 0, 0, { 60, 62 });
    addTrack(*project, "Piano B", u8(soundFontPath("TimGM6mb.sf2")), 0, 0, { 64, 65 });

    const fs::path dir = tempDir("two-fonts");
    const auto result = exportGameMusic(*project, u8(dir / "duo.mid"), 0.0, 1.5, false, {}, testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;

    std::string error;
    auto trimmed = SoundFontFile::load(u8(dir / "duo.sf2"), &error);
    ASSERT_TRUE(trimmed) << error;
    ASSERT_EQ(trimmed->presets().size(), 2u);
    EXPECT_TRUE(trimmed->findPreset(0, 0));
    EXPECT_TRUE(trimmed->findPreset(1, 0)); // moved to bank 1, and the MIDI selects bank 1
    const QJsonArray channels = readManifest(dir / "duo.json")["channels"].toArray();
    EXPECT_EQ(channels[1].toObject()["bank"].toInt(), 1);
}

TEST(GameMusicPackage, MuteSoloLoopAndNoSoundFontMode)
{
    auto project = AudacityProject::Create();
    addTrack(*project, "One", "", 0, 0, { 60 });
    NoteTrack* two = addTrack(*project, "Two", "", 0, 40, { 62 });
    NoteTrack* muted = addTrack(*project, "Muted", "", 0, 50, { 64 });
    muted->SetMute(true);
    two->SetSolo(false);
    auto& region = ViewInfo::Get(*project).playRegion;
    region.SetAllTimes(0.0, 1.2);
    region.SetActive(true);

    const fs::path dir = tempDir("modes");
    GameMusicOptions options;
    options.soundFont = SoundFontMode::None;
    const auto result = exportGameMusic(*project, u8(dir / "plain.mid"), 0.0, 1.5, false, options, testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_FALSE(fs::exists(dir / "plain.sf2"));

    const QJsonObject manifest = readManifest(dir / "plain.json");
    EXPECT_TRUE(manifest["soundFont"].isNull());
    EXPECT_EQ(manifest["channels"].toArray().size(), 2); // the muted track is left out
    const QJsonObject loop = manifest["loop"].toObject();
    EXPECT_DOUBLE_EQ(loop["endSeconds"].toDouble(), 1.2);
    EXPECT_GT(loop["endTick"].toInt(), 0);

    // The loop markers are in the MIDI file
    std::ifstream in(dir / "plain.mid", std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_NE(bytes.find("loopStart"), std::string::npos);
    EXPECT_NE(bytes.find("loopEnd"), std::string::npos);

    // Soloing a track exports only that one
    two->SetSolo(true);
    const auto soloed = exportGameMusic(*project, u8(dir / "solo.mid"), 0.0, 1.5, false, options, testEnvironment());
    ASSERT_TRUE(soloed.ok);
    EXPECT_EQ(readManifest(dir / "solo.json")["channels"].toArray().size(), 1);
}

TEST(GameMusicPackage, NoMidiTracksIsAnError)
{
    auto project = AudacityProject::Create();
    const fs::path dir = tempDir("empty");
    const auto result = exportGameMusic(*project, u8(dir / "none.mid"), 0.0, 1.0, false, {}, testEnvironment());
    EXPECT_FALSE(result.ok);
    EXPECT_FALSE(result.error.empty());
}

TEST(GameMusicPackage, CompressedSoundFontIsMuchSmallerAndSoundsClose)
{
    if (!haveSoundFont("GeneralUser-GS.sf2")) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    const std::string sf = u8(soundFontPath("GeneralUser-GS.sf2"));
    auto project = AudacityProject::Create();
    addTrack(*project, "Keys", sf, 0, 0, { 60, 64, 67, 72 });
    addTrack(*project, "Drums", sf, 128, 0, { 36, 42, 38, 42 });

    const fs::path dir = tempDir("compressed");
    GameMusicOptions plain;
    ASSERT_TRUE(exportGameMusic(*project, u8(dir / "plain.mid"), 0.0, 2.0, false, plain, testEnvironment()).ok);
    GameMusicOptions small;
    small.soundFont = SoundFontMode::TrimmedCompressed;
    const auto result = exportGameMusic(*project, u8(dir / "small.mid"), 0.0, 2.0, false, small, testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;
    ASSERT_TRUE(fs::exists(dir / "small.sf3"));
    EXPECT_FALSE(fs::exists(dir / "small.sf2"));
    EXPECT_LT(fs::file_size(dir / "small.sf3") * 4, fs::file_size(dir / "plain.sf2"));

    std::string error;
    auto sf3 = SoundFontFile::load(u8(dir / "small.sf3"), &error);
    ASSERT_TRUE(sf3) << error;
    EXPECT_TRUE(sf3->isSf3());
    EXPECT_EQ(sf3->presets().size(), 2u);
    EXPECT_EQ(readManifest(dir / "small.json")["soundFontFormat"].toString(), "sf3");

    // Lossy, so close rather than equal; FluidSynth reads SF3
    const auto reference = renderMidi(u8(dir / "small.mid"), sf, 2.5);
    const auto compressed = renderMidi(u8(dir / "small.mid"), u8(dir / "small.sf3"), 2.5);
    EXPECT_GT(rms(compressed), 0.005);
    EXPECT_LT(rmsDifference(reference, compressed), rms(reference) * 0.35);
}

TEST(GameMusicPackage, Sf3SourceToSf3OutputKeepsTheOriginalSamples)
{
    if (!haveSoundFont("MuseScore_General.sf3")) {
        GTEST_SKIP() << "MuseScore_General.sf3 not downloaded";
    }
    const std::string sf = u8(soundFontPath("MuseScore_General.sf3"));
    auto project = AudacityProject::Create();
    addTrack(*project, "Strings", sf, 0, 48, { 55, 59, 62, 67 }, 0.1, 0.4);

    const fs::path dir = tempDir("sf3-to-sf3");
    GameMusicOptions options;
    options.soundFont = SoundFontMode::TrimmedCompressed;
    const auto result = exportGameMusic(*project, u8(dir / "strings.mid"), 0.0, 2.0, false, options, testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;

    const auto full = renderMidi(u8(dir / "strings.mid"), sf, 2.5);
    const auto small = renderMidi(u8(dir / "strings.mid"), u8(dir / "strings.sf3"), 2.5);
    EXPECT_GT(rms(full), 0.005);
    EXPECT_LT(rmsDifference(full, small), rms(full) * 0.01) << "the Ogg samples are copied, not re-encoded";
}
