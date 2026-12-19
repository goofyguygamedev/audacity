/*
* Audacity: A Digital Audio Editor
*
* daw/main: "Export effects" in the game music export (TASK-0023): track effects baked into extra
* SoundFont instruments. The planner tests are pure; the rest export a project, play the .mid with
* FluidSynth's own file player (as a game engine using FluidSynth would) and compare it with the
* original instrument. They skip when the SoundFonts aren't downloaded.
*/
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <numeric>

#include <fluidsynth.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "au3-note-track/MidiTrackSound.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/NoteTrackSynth.h"
#include "au3-project/Project.h"
#include "au3-realtime-effects/EffectCurveSchedule.h"
#include "au3-realtime-effects/RealtimeEffectList.h"
#include "au3-realtime-effects/RealtimeEffectState.h"
#include "au3-track/Track.h"
#include "allegro.h"

#include "au3-import-export/ExportPluginRegistry.h"
#include "miditrack/internal/gameexport/effectbake.h"
#include "miditrack/internal/gameexport/gamemusicexportplugin.h"
#include "miditrack/internal/gameexport/gamemusicpackage.h"
#include "miditrack/internal/gameexport/soundfontsubset.h"
#include "miditrack/internal/gameexport/vorbisencoder.h"

#include "project/tests/mocks/dummyeffectinstancefactory.h"

using namespace au::miditrack::gameexport;
namespace fs = std::filesystem;

// ---- Quantizing and planning (pure) ----------------------------------------------------------------

TEST(GameMusicBake, LengthBucketsLayersAndCurveLevels)
{
    const std::vector<double> holds { 0.1, 0.2, 0.35, 0.6, 1.0 };
    EXPECT_EQ(lengthBucket(holds, 0.12), 0u);
    EXPECT_EQ(lengthBucket(holds, 0.18), 1u);
    EXPECT_EQ(lengthBucket(holds, 0.6), 3u);
    EXPECT_EQ(lengthBucket(holds, 30.0), 4u);
    EXPECT_EQ(lengthBucket(holds, 0.0), 0u);

    // Layers cover 1..127 without gaps
    for (int layers : { 1, 2, 4, 8 }) {
        int next = 1;
        for (int l = 0; l < layers; ++l) {
            const auto [lo, hi] = velocityLayerRange(l, layers);
            EXPECT_EQ(lo, next);
            EXPECT_GE(hi, lo);
            next = hi + 1;
        }
        EXPECT_EQ(next, 128);
    }
    EXPECT_EQ(velocityLayer(1, 4), 0);
    EXPECT_EQ(velocityLayer(31, 4), 0);
    EXPECT_EQ(velocityLayer(32, 4), 1);
    EXPECT_EQ(velocityLayer(127, 4), 3);

    EXPECT_EQ(curveLevel(0.2f, 3), 0);
    EXPECT_EQ(curveLevel(0.3f, 3), 1);
    EXPECT_EQ(curveLevel(0.8f, 3), 2);
    EXPECT_EQ(curveLevel(0.49f, 2), 0);
    EXPECT_EQ(curveLevel(0.51f, 2), 1);
    EXPECT_FLOAT_EQ(curveLevelAmount(1, 3), 0.5f);

    // Every detail level has ascending lengths
    for (BakeDetail d : { BakeDetail::Compact, BakeDetail::Balanced, BakeDetail::Precise }) {
        const auto s = bakeDetailSettings(d);
        EXPECT_TRUE(std::is_sorted(s.holdSeconds.begin(), s.holdSeconds.end()));
        EXPECT_GE(s.holdSeconds.size(), 5u);
    }
}

TEST(GameMusicBake, TracksWithTheSameInstrumentAndEffectsShareAVariant)
{
    const std::vector<BakeTrackInfo> tracks {
        { "A", "piano|reverb", true, 0 },
        { "B", "piano|reverb", true, 0 },
        { "C", "bass|reverb", true, 0 },
    };
    const std::vector<BakeNote> notes { { 0, {} }, { 1, {} }, { 2, {} }, { 0, {} } };
    const BakePlan plan = planBake(tracks, notes, 4);
    ASSERT_EQ(plan.variants.size(), 2u);
    EXPECT_EQ(plan.noteVariant, (std::vector<int> { 0, 0, 1, 0 }));
    EXPECT_EQ(plan.variants[0].noteCount, 3u);
    EXPECT_TRUE(plan.warnings.empty());
}

TEST(GameMusicBake, CurveAmountsMakeVariantsAndOffMeansDry)
{
    const std::vector<BakeTrackInfo> tracks { { "Lead", "lead|delay~curve", false, 1 } };
    const std::vector<BakeNote> notes { { 0, { 0.0f } }, { 0, { 0.5f } }, { 0, { 1.0f } }, { 0, { 0.95f } } };
    const BakePlan plan = planBake(tracks, notes, 8);
    ASSERT_EQ(plan.variants.size(), 2u);
    EXPECT_EQ(plan.noteVariant, (std::vector<int> { -1, 0, 1, 1 }));
    EXPECT_EQ(plan.variants[0].levels, (std::vector<int> { 1 }));
    EXPECT_EQ(plan.variants[1].levels, (std::vector<int> { 2 }));
}

TEST(GameMusicBake, OverTheBudgetCurvesSimplifyFirstThenTheLeastUsedGoDry)
{
    const std::vector<BakeTrackInfo> tracks {
        { "Lead", "lead|delay~curve", false, 1 },
        { "Pad", "pad|reverb", true, 0 },
    };
    std::vector<BakeNote> notes;
    for (int i = 0; i < 3; ++i) {
        notes.push_back({ 0, { 0.5f } });
    }
    for (int i = 0; i < 5; ++i) {
        notes.push_back({ 0, { 1.0f } });
    }
    notes.push_back({ 1, {} });
    notes.push_back({ 1, {} });

    // 3 variants wanted, 2 allowed: on/off curves merge the lead's two
    const BakePlan two = planBake(tracks, notes, 2);
    EXPECT_EQ(two.variants.size(), 2u);
    EXPECT_EQ(two.curveLevels, 2);
    ASSERT_EQ(two.warnings.size(), 1u);
    EXPECT_NE(two.warnings[0].find("on/off"), std::string::npos);
    EXPECT_TRUE(std::all_of(two.noteVariant.begin(), two.noteVariant.end(), [](int v) { return v >= 0; }));

    // 1 allowed: the lead (8 notes) keeps its variant, the pad's 2 notes play dry
    const BakePlan one = planBake(tracks, notes, 1);
    ASSERT_EQ(one.variants.size(), 1u);
    EXPECT_EQ(one.variants[0].groupKey, "lead|delay~curve");
    EXPECT_EQ(one.noteVariant[8], -1);
    EXPECT_EQ(one.noteVariant[9], -1);
    EXPECT_TRUE(std::any_of(one.warnings.begin(), one.warnings.end(), [](const std::string& w) {
        return w.find("\"Pad\"") != std::string::npos && w.find("without its effects") != std::string::npos;
    }));

    // Same input, same plan
    const BakePlan again = planBake(tracks, notes, 1);
    EXPECT_EQ(again.noteVariant, one.noteVariant);
}

// ---- Exports with baked effects -------------------------------------------------------------------

namespace {
//! A realtime effect: out = gain * in, plus `echo` x the input delayed by `delaySeconds`
class TestEffectInstance final : public EffectInstance
{
public:
    TestEffectInstance(float gain, float echo, double delaySeconds)
        : m_gain(gain), m_echo(echo), m_delaySeconds(delaySeconds) {}

    size_t GetBlockSize() const override { return 512; }
    size_t SetBlockSize(size_t n) override { return n; }
    unsigned GetAudioInCount() const override { return 2; }
    unsigned GetAudioOutCount() const override { return 2; }
    bool ProcessInitialize(EffectSettings&, double, ChannelNames) override { return true; }
    bool ProcessFinalize() noexcept override { return true; }
    size_t ProcessBlock(EffectSettings&, const float* const* in, float* const* out, size_t len) override
    {
        for (size_t i = 0; i < len; ++i) {
            for (int c = 0; c < 2; ++c) {
                float y = m_gain * in[c][i];
                if (!m_line[c].empty()) {
                    float& slot = m_line[c][m_pos];
                    y += m_echo * slot;
                    slot = in[c][i];
                }
                out[c][i] = y;
            }
            if (!m_line[0].empty()) {
                m_pos = (m_pos + 1) % m_line[0].size();
            }
        }
        return len;
    }
    bool RealtimeInitialize(EffectSettings&, double rate, size_t) override
    {
        const size_t n = m_echo != 0.0f ? static_cast<size_t>(m_delaySeconds * rate) : 0;
        m_line[0].assign(n, 0.0f);
        m_line[1].assign(n, 0.0f);
        m_pos = 0;
        return true;
    }
    bool RealtimeAddProcessor(EffectSettings&, EffectOutputs*, unsigned, float) override { return true; }
    bool RealtimeFinalize(EffectSettings&) noexcept override { return true; }
    size_t RealtimeProcess(size_t, EffectSettings& s, const float* const* in, float* const* out, size_t n) override
    {
        return ProcessBlock(s, in, out, n);
    }

private:
    float m_gain;
    float m_echo;
    double m_delaySeconds;
    std::vector<float> m_line[2];
    size_t m_pos = 0;
};

class TestEffectFactory final : public au::project::DummyEffectInstanceFactory
{
public:
    TestEffectFactory(float gain, float echo, double delay)
        : m_gain(gain), m_echo(echo), m_delay(delay) {}
    std::shared_ptr<EffectInstance> MakeInstance() const override
    {
        return std::make_shared<TestEffectInstance>(m_gain, m_echo, m_delay);
    }

private:
    float m_gain;
    float m_echo;
    double m_delay;
};

const PluginID kUnity = wxT("au-test:unity");
const PluginID kHalve = wxT("au-test:halve");
const PluginID kEcho = wxT("au-test:echo");

RealtimeEffectState::EffectFactory::Scope testEffects()
{
    static TestEffectFactory unity(1.0f, 0.0f, 0.0);
    static TestEffectFactory halve(0.5f, 0.0f, 0.0);
    static TestEffectFactory echo(1.0f, 0.5f, 0.3);
    return RealtimeEffectState::EffectFactory::Scope {
        [](const PluginID& id) -> const EffectInstanceFactory* {
            if (id == kHalve) {
                return &halve;
            }
            if (id == kEcho) {
                return &echo;
            }
            return &unity;
        }
    };
}

std::shared_ptr<RealtimeEffectState> addEffect(NoteTrack& track, const PluginID& id)
{
    auto state = RealtimeEffectState::make_shared(id);
    EXPECT_TRUE(RealtimeEffectList::Get(track).AddState(state));
    return state;
}

fs::path soundFontPath()
{
    return fs::path(DAW_TEST_SOUNDFONT_DIR) / "GeneralUser-GS.sf2";
}

std::string u8(const fs::path& p)
{
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

fs::path tempDir(const char* name)
{
    const fs::path dir = fs::temp_directory_path() / "daw-gamemusic-bake-tests" / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

struct TestNote {
    double start;
    double length;
    int pitch;
    int velocity;
};

NoteTrack* addTrack(AudacityProject& project, const std::string& name, int program, const std::vector<TestNote>& notes)
{
    auto* track = TrackList::Get(project).Add(std::make_shared<NoteTrack>());
    track->SetName(wxString::FromUTF8(name));
    auto& sound = MidiTrackSound::Get(*track);
    sound.soundFont = u8(soundFontPath());
    sound.bank = 0;
    sound.program = program;
    Alg_seq& seq = track->GetSeq();
    seq.convert_to_seconds();
    int id = 0;
    double end = 0.0;
    for (const auto& n : notes) {
        seq.add_event(seq.create_note(n.start, 0, id++, static_cast<float>(n.pitch), static_cast<float>(n.velocity), n.length), 0);
        end = std::max(end, n.start + n.length);
    }
    seq.set_dur(end + 0.5);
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

//! FluidSynth's file player with its default reverb and chorus on (as the app's synth has them)
std::vector<float> renderMidi(const std::string& midPath, const std::string& soundFont, double seconds)
{
    notetracksynth::ListPresets(soundFont);
    fluid_settings_t* settings = new_fluid_settings();
    fluid_settings_setnum(settings, "synth.sample-rate", 44100.0);
    fluid_settings_setnum(settings, "synth.gain", 0.6);
    fluid_settings_setint(settings, "synth.polyphony", 256);
    fluid_settings_setstr(settings, "player.timing-source", "sample");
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

//! RMS of interleaved stereo in [from, to) seconds
double rmsBetween(const std::vector<float>& v, double from, double to)
{
    const size_t a = std::min(v.size(), static_cast<size_t>(from * 44100.0) * 2);
    const size_t b = std::min(v.size(), static_cast<size_t>(to * 44100.0) * 2);
    double sum = 0.0;
    for (size_t i = a; i < b; ++i) {
        sum += static_cast<double>(v[i]) * v[i];
    }
    return b > a ? std::sqrt(sum / static_cast<double>(b - a)) : 0.0;
}

double db(double x)
{
    return 20.0 * std::log10(std::max(x, 1e-12));
}

QJsonObject readManifest(const fs::path& path)
{
    QFile file(QString::fromStdString(u8(path)));
    EXPECT_TRUE(file.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(file.readAll()).object();
}

std::vector<uint8_t> readBytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool contains(const std::vector<uint8_t>& bytes, const std::vector<uint8_t>& pattern)
{
    return std::search(bytes.begin(), bytes.end(), pattern.begin(), pattern.end()) != bytes.end();
}

GameMusicOptions bakeOptions()
{
    GameMusicOptions options;
    options.bakeEffects = true;
    options.bakeDetail = BakeDetail::Balanced;
    options.tailSeconds = 3.0;
    return options;
}

// Note lengths on Balanced's buckets and one velocity per layer, so the bake has no rounding to do
const std::vector<TestNote> kPhrase {
    { 0.10, 0.20, 60, 110 },
    { 0.50, 0.60, 64, 110 },
    { 1.30, 1.00, 67, 50 },
    { 1.30, 0.35, 72, 110 }, // a chord: two presets at one tick
    { 2.60, 0.20, 60, 50 },
};
}

TEST(GameMusicBake, BakedWithoutAnAudibleEffectSoundsLikeTheOriginal)
{
    if (!fs::exists(soundFontPath())) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    const auto scope = testEffects();
    auto project = AudacityProject::Create();
    auto* track = addTrack(*project, "Piano", 0, kPhrase);

    const fs::path dir = tempDir("identity");
    // Reference: no effects, the plain export
    const auto plain = exportGameMusic(*project, u8(dir / "plain.mid"), 0.0, 4.0, false, {}, testEnvironment());
    ASSERT_TRUE(plain.ok) << plain.error;

    addEffect(*track, kUnity);
    const auto result = exportGameMusic(*project, u8(dir / "baked.mid"), 0.0, 4.0, false, bakeOptions(), testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;

    const QJsonObject manifest = readManifest(dir / "baked.json");
    const QJsonObject baked = manifest["bakedEffects"].toObject();
    ASSERT_EQ(baked["instruments"].toArray().size(), 1);
    EXPECT_TRUE(manifest["channels"].toArray()[0].toObject()["baked"].toBool());

    const auto reference = renderMidi(u8(dir / "plain.mid"), u8(dir / "plain.sf2"), 5.0);
    const auto bakedSound = renderMidi(u8(dir / "baked.mid"), u8(dir / "baked.sf2"), 5.0);
    ASSERT_FALSE(reference.empty());
    ASSERT_FALSE(bakedSound.empty());

    // Same overall level, and the same loudness over time (50 ms windows) where something plays
    EXPECT_NEAR(db(rmsBetween(bakedSound, 0.0, 5.0)), db(rmsBetween(reference, 0.0, 5.0)), 1.0);
    const double peak = db(rmsBetween(reference, 0.0, 5.0)) + 10.0;
    double sumDiff = 0.0;
    int windows = 0;
    for (double t = 0.0; t < 4.5; t += 0.05) {
        const double r = db(rmsBetween(reference, t, t + 0.05));
        if (r < peak - 40.0) {
            continue;
        }
        sumDiff += std::abs(db(rmsBetween(bakedSound, t, t + 0.05)) - r);
        ++windows;
    }
    ASSERT_GT(windows, 20);
    std::cout << "[ bake     ] level " << db(rmsBetween(bakedSound, 0.0, 5.0)) - db(rmsBetween(reference, 0.0, 5.0))
              << " dB, mean window difference " << sumDiff / windows << " dB over " << windows << " windows\n";
    EXPECT_LT(sumDiff / windows, 1.5) << "mean loudness difference per window, dB";
}

TEST(GameMusicBake, AnEchoIsBakedIntoTheInstrument)
{
    if (!fs::exists(soundFontPath())) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    const auto scope = testEffects();
    auto project = AudacityProject::Create();
    // A short pluck (marimba): its echo 0.3 s later is clearly apart from it
    auto* track = addTrack(*project, "Marimba", 12, { { 0.2, 0.1, 72, 110 } });
    const fs::path dir = tempDir("echo");
    ASSERT_TRUE(exportGameMusic(*project, u8(dir / "dry.mid"), 0.0, 2.0, false, {}, testEnvironment()).ok);

    addEffect(*track, kEcho);
    const auto result = exportGameMusic(*project, u8(dir / "wet.mid"), 0.0, 2.0, false, bakeOptions(), testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;

    const auto dry = renderMidi(u8(dir / "dry.mid"), u8(dir / "dry.sf2"), 2.0);
    const auto wet = renderMidi(u8(dir / "wet.mid"), u8(dir / "wet.sf2"), 2.0);
    const double direct = rmsBetween(wet, 0.2, 0.3);
    const double echoWet = rmsBetween(wet, 0.5, 0.6);
    const double echoDry = rmsBetween(dry, 0.5, 0.6);
    EXPECT_NEAR(db(direct), db(rmsBetween(dry, 0.2, 0.3)), 1.5);
    std::cout << "[ bake     ] direct " << db(direct) << " dB, echo " << db(echoWet) << " dB (dry: " << db(echoDry) << " dB)\n";
    EXPECT_GT(db(echoWet), db(echoDry) + 3.0) << "the echo is in the baked note";
}

TEST(GameMusicBake, ACurveSwitchesToTheBakedInstrumentWhereItIsOn)
{
    if (!fs::exists(soundFontPath())) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    const auto scope = testEffects();
    auto project = AudacityProject::Create();
    std::vector<TestNote> notes;
    for (int i = 0; i < 4; ++i) {
        notes.push_back({ 0.1 + 0.5 * i, 0.35, 64, 110 });   // first 2 s: curve at 0
        notes.push_back({ 2.1 + 0.5 * i, 0.35, 64, 110 });   // next 2 s: curve at 1
    }
    auto* track = addTrack(*project, "Organ", 16, notes);
    auto state = addEffect(*track, kHalve);
    state->SetCurveId(5);
    auto schedule = std::make_shared<EffectCurveSchedule>();
    schedule->segments.push_back({ 0.0, 2.0, { 0.0f, 0.0f } });
    schedule->segments.push_back({ 2.0, 4.1, { 1.0f, 1.0f } });
    state->SetCurveSchedule(schedule);

    const fs::path dir = tempDir("curve");
    const auto result = exportGameMusic(*project, u8(dir / "curve.mid"), 0.0, 4.5, false, bakeOptions(), testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;

    const QJsonObject manifest = readManifest(dir / "curve.json");
    const QJsonArray instruments = manifest["bakedEffects"].toObject()["instruments"].toArray();
    ASSERT_EQ(instruments.size(), 1);
    EXPECT_EQ(instruments[0].toObject()["notes"].toInt(), 4);
    const int bank = instruments[0].toObject()["bank"].toInt();
    EXPECT_GE(bank, 1);

    // The MIDI starts on the dry instrument (bank 0) and switches to the baked bank later
    const auto mid = readBytes(dir / "curve.mid");
    EXPECT_TRUE(contains(mid, { 0xB0, 0x00, 0x00 }));
    EXPECT_TRUE(contains(mid, { 0xB0, 0x00, static_cast<uint8_t>(bank) }));
    // Reverb and chorus sends off on the baked channel
    EXPECT_TRUE(contains(mid, { 0xB0, 91, 0 }));
    EXPECT_TRUE(contains(mid, { 0xB0, 93, 0 }));

    // The baked half is the halving effect: 6 dB quieter
    const auto sound = renderMidi(u8(dir / "curve.mid"), u8(dir / "curve.sf2"), 4.5);
    const double first = rmsBetween(sound, 0.1, 1.9);
    const double second = rmsBetween(sound, 2.1, 3.9);
    std::cout << "[ bake     ] baked half vs dry half " << db(second) - db(first) << " dB\n";
    EXPECT_NEAR(db(second) - db(first), -6.0, 1.5);

    // The SoundFont has the dry organ and the baked one
    const auto sf = SoundFontFile::load(u8(dir / "curve.sf2"));
    ASSERT_TRUE(sf);
    EXPECT_TRUE(sf->findPreset(0, 16).has_value());
    EXPECT_TRUE(std::any_of(sf->presets().begin(), sf->presets().end(), [bank](const auto& p) { return p.bank == bank; }));
}

TEST(GameMusicBake, MaxBakedInstrumentsIsRespectedAndTheRestPlayDry)
{
    if (!fs::exists(soundFontPath())) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    const auto scope = testEffects();
    auto project = AudacityProject::Create();
    auto* piano = addTrack(*project, "Piano", 0, { { 0.1, 0.2, 60, 100 }, { 0.5, 0.2, 62, 100 }, { 0.9, 0.2, 64, 100 } });
    auto* guitar = addTrack(*project, "Guitar", 24, { { 0.1, 0.2, 55, 100 } });
    auto* strings = addTrack(*project, "Strings", 48, { { 0.1, 0.6, 48, 100 } });
    for (auto* t : { piano, guitar, strings }) {
        addEffect(*t, kHalve);
    }

    GameMusicOptions options = bakeOptions();
    options.maxBakedInstruments = 1;
    options.soundFont = SoundFontMode::TrimmedCompressed;
    const fs::path dir = tempDir("budget");
    const auto result = exportGameMusic(*project, u8(dir / "band.mid"), 0.0, 1.5, false, options, testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_TRUE(fs::exists(dir / "band.sf3"));

    const QJsonObject manifest = readManifest(dir / "band.json");
    const QJsonArray instruments = manifest["bakedEffects"].toObject()["instruments"].toArray();
    ASSERT_EQ(instruments.size(), 1);
    EXPECT_EQ(instruments[0].toObject()["tracks"].toArray()[0].toString(), "Piano");
    for (const char* name : { "\"Guitar\"", "\"Strings\"" }) {
        EXPECT_TRUE(std::any_of(result.warnings.begin(), result.warnings.end(), [name](const std::string& w) {
            return w.find(name) != std::string::npos && w.find("without its effects") != std::string::npos;
        })) << name;
    }
    const QJsonArray channels = manifest["channels"].toArray();
    EXPECT_TRUE(channels[0].toObject()["baked"].toBool());
    EXPECT_FALSE(channels[1].toObject()["baked"].toBool());

    // The compressed SoundFont reads back with the dry presets and the baked bank
    const auto sf = SoundFontFile::load(u8(dir / "band.sf3"));
    ASSERT_TRUE(sf);
    EXPECT_TRUE(sf->isSf3());
    EXPECT_TRUE(sf->findPreset(0, 24).has_value());
    EXPECT_TRUE(sf->findPreset(0, 48).has_value());
    EXPECT_FALSE(sf->findPreset(0, 0).has_value()) << "every piano note is baked, so the dry piano isn't needed";
}

TEST(GameMusicBake, NoSoundFontMeansNothingToBakeInto)
{
    const auto scope = testEffects();
    auto project = AudacityProject::Create();
    auto* track = addTrack(*project, "Piano", 0, { { 0.1, 0.2, 60, 100 } });
    addEffect(*track, kHalve);
    GameMusicOptions options = bakeOptions();
    options.soundFont = SoundFontMode::None;
    const fs::path dir = tempDir("none");
    const auto result = exportGameMusic(*project, u8(dir / "plain.mid"), 0.0, 1.0, false, options, testEnvironment());
    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_TRUE(std::any_of(result.warnings.begin(), result.warnings.end(), [](const std::string& w) {
        return w.find("Export effects") != std::string::npos;
    }));
    EXPECT_FALSE(fs::exists(dir / "plain.sf2"));
}

TEST(GameMusicBake, CancellingStopsTheExport)
{
    if (!fs::exists(soundFontPath())) {
        GTEST_SKIP() << "GeneralUser-GS.sf2 not downloaded";
    }
    const auto scope = testEffects();
    auto project = AudacityProject::Create();
    auto* track = addTrack(*project, "Piano", 0, kPhrase);
    addEffect(*track, kHalve);
    GameMusicOptions options = bakeOptions();
    options.progress = [](double) { return false; };
    const fs::path dir = tempDir("cancel");
    const auto result = exportGameMusic(*project, u8(dir / "song.mid"), 0.0, 4.0, false, options, testEnvironment());
    EXPECT_FALSE(result.ok);
    EXPECT_TRUE(result.cancelled);
}

// AU4 builds the format list at startup, when only miditrack's format is registered, and
// again after registering the built-in formats (and for every project window)
TEST(GameMusicBake, RebuildingTheFormatListAddsLaterFormatsAndListsEachOnce)
{
    au::miditrack::gameexport::GameMusicExportPlugin::Register();
    auto find = [](const char* id) {
        std::vector<const ExportPlugin*> found;
        for (auto [plugin, index] : ExportPluginRegistry::Get()) {
            if (plugin->GetFormatInfo(index).format == wxString(id)) {
                found.push_back(plugin);
            }
        }
        return found;
    };
    auto count = [] {
        int n = 0;
        for (auto it = ExportPluginRegistry::Get().begin(); it != ExportPluginRegistry::Get().end(); ++it) {
            ++n;
        }
        return n;
    };

    ExportPluginRegistry::Get().Initialize();
    const auto first = find("GameMIDI");
    ASSERT_EQ(first.size(), 1u);
    const int before = count();

    // A format registered later, as Au3Exporter::init registers the built-in ones
    static ExportPluginRegistry::RegisteredPlugin later {
        "DawTestLaterFormat",
        [] { return std::make_unique<au::miditrack::gameexport::GameMusicExportPlugin>(); }
    };
    ExportPluginRegistry::Get().Initialize();
    ExportPluginRegistry::Get().Initialize();

    EXPECT_EQ(count(), before + 1) << "the later format is added once";
    const auto again = find("GameMIDI");
    ASSERT_EQ(again.size(), 2u) << "GameMIDI itself, and the test format that reuses its plugin class";
    EXPECT_TRUE(again[0] == first[0] || again[1] == first[0]) << "the plugin object that was already listed is kept";
}
