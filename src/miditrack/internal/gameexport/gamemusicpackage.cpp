/*
* Audacity: A Digital Audio Editor
*
* daw/main: see gamemusicpackage.h
*/
#include "gamemusicpackage.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include "au3-import-export/ExportUtils.h"
#include "au3-note-track/MidiLoopRegions.h"
#include "au3-note-track/MidiTrackSound.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-numeric-formats/ProjectMusicalKey.h"
#include "au3-numeric-formats/ProjectTimeSignature.h"
#include "au3-project/Project.h"
#include "au3-clip-processing/FadeSpline.h"
#include "au3-time-frequency-selection/ViewInfo.h"
#include "au3-track/Track.h"
#include "au3-wave-track/WaveTrack.h"
#include "allegro.h"

#include "smfwriter.h"

using namespace au::miditrack::gameexport;
namespace fs = std::filesystem;

namespace {
constexpr int DRUM_CHANNEL = 9;
constexpr int FADE_STEPS_PER_SECOND = 32;

// General MIDI controllers
constexpr int CC_BANK_MSB = 0;
constexpr int CC_VOLUME = 7;
constexpr int CC_PAN = 10;
constexpr int CC_EXPRESSION = 11;
constexpr int CC_BANK_LSB = 32;
constexpr int CC_LOOP_START = 111; // RPG Maker convention: playback loops back here from the end

std::string toUtf8(const wxString& s)
{
    return s.ToStdString(wxConvUTF8);
}

std::string pathToUtf8(const fs::path& p)
{
    const auto u8 = p.u8string();
    return std::string(u8.begin(), u8.end());
}

//! SoundFont controllers (CC7, CC11) attenuate on a concave curve: gain = (value / 127)^2
int gainToController(double gain)
{
    return static_cast<int>(std::lround(127.0 * std::sqrt(std::clamp(gain, 0.0, 1.0))));
}

int panToController(double pan)
{
    return std::clamp(static_cast<int>(std::lround(64.0 + std::clamp(pan, -1.0, 1.0) * 63.0)), 0, 127);
}

const char* const NOTE_NAMES[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

struct TrackPlan {
    const NoteTrack* track = nullptr;
    std::string name;
    std::string fontPath;
    std::shared_ptr<SoundFontFile> font;
    int requestedBank = 0;
    int requestedProgram = 0;
    std::optional<size_t> preset;   //!< in `font`, what FluidSynth plays for the request
    std::string presetName;
    int bank = 0;                   //!< in the exported MIDI/SoundFont
    int program = 0;
    bool drums = false;
    int channel = 0;
    bool sharesChannel = false;     //!< plays on another track's channel (and instrument)
    double volume = 1.0;
    double pan = 0.0;
};

bool writeFile(const std::string& path, const void* data, size_t size, std::string& error)
{
    std::ofstream out(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (out) {
        out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    }
    if (!out) {
        error = "Can't write " + path;
        return false;
    }
    return true;
}

std::string readTextFile(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

//! Licence texts that ship next to a SoundFont: <dir>/licenses/<stem>* (how the app bundles them)
std::vector<fs::path> licenseFiles(const fs::path& soundFont)
{
    std::vector<fs::path> result;
    const fs::path dir = soundFont.parent_path() / "licenses";
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) {
        return result;
    }
    std::string stem = pathToUtf8(soundFont.stem());
    std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        std::string name = pathToUtf8(entry.path().filename());
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (entry.is_regular_file() && name.rfind(stem, 0) == 0) {
            result.push_back(entry.path());
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}
}

GameMusicResult au::miditrack::gameexport::exportGameMusic(const AudacityProject& project, const std::string& midPath, double t0,
                                                           double t1, bool selectedOnly, const GameMusicOptions& options,
                                                           const GameMusicEnvironment& env)
{
    GameMusicResult result;
    auto warn = [&result](const std::string& w) { result.warnings.push_back(w); };

    const TrackList& tracks = TrackList::Get(project);
    std::vector<TrackPlan> plans;
    for (const PlayableTrack* t : ExportUtils::FindExportOtherPlayableTracks(tracks, selectedOnly)) {
        if (const auto* nt = dynamic_cast<const NoteTrack*>(t)) {
            TrackPlan plan;
            plan.track = nt;
            plan.name = toUtf8(nt->GetName());
            plans.push_back(std::move(plan));
        }
    }
    if (plans.empty()) {
        result.error = "There are no MIDI tracks to export. This format exports MIDI tracks only.";
        return result;
    }
    if (!(t1 > t0)) {
        result.error = "There is nothing to export.";
        return result;
    }
    if (!ExportUtils::FindExportWaveTracks(tracks, selectedOnly).empty()) {
        warn("Audio tracks aren't part of a MIDI file and were left out. Export them as OGG or WAV and play them alongside.");
    }

    // --- Instruments -------------------------------------------------------------------------
    std::map<std::string, std::shared_ptr<SoundFontFile> > fonts;
    for (TrackPlan& plan : plans) {
        const MidiTrackSound& sound = MidiTrackSound::Get(*plan.track);
        plan.requestedBank = sound.bank.load();
        plan.requestedProgram = sound.program.load();
        plan.drums = sound.isDrums();
        plan.volume = sound.volume.load();
        plan.pan = sound.pan.load();
        plan.fontPath = env.resolveSoundFont ? env.resolveSoundFont(sound.soundFont) : sound.soundFont;

        if (!plan.fontPath.empty()) {
            auto it = fonts.find(plan.fontPath);
            if (it == fonts.end()) {
                std::string error;
                auto font = SoundFontFile::load(plan.fontPath, &error);
                if (!font) {
                    warn("Can't read the SoundFont " + plan.fontPath + ": " + error);
                }
                it = fonts.emplace(plan.fontPath, font).first;
            }
            plan.font = it->second;
        } else {
            warn("Track \"" + plan.name + "\" has no SoundFont.");
        }
        if (plan.font) {
            plan.preset = plan.font->resolvePreset(plan.requestedBank, plan.requestedProgram);
            if (plan.preset) {
                plan.presetName = plan.font->presets()[*plan.preset].name;
            } else {
                warn("Track \"" + plan.name + "\": its SoundFont has no instrument for bank " + std::to_string(plan.requestedBank)
                     + ", program " + std::to_string(plan.requestedProgram) + ".");
            }
        }
        plan.bank = plan.preset ? plan.font->presets()[*plan.preset].bank : plan.requestedBank;
        plan.program = plan.preset ? plan.font->presets()[*plan.preset].program : plan.requestedProgram;
    }

    // --- Channels: drums on channel 10 (index 9), every other track on its own channel ---------
    {
        std::vector<int> free;
        for (int c = 0; c < 16; ++c) {
            if (c != DRUM_CHANNEL) {
                free.push_back(c);
            }
        }
        const TrackPlan* drumOwner = nullptr;
        for (TrackPlan& plan : plans) {
            if (plan.drums) {
                plan.channel = DRUM_CHANNEL;
                if (drumOwner) {
                    plan.sharesChannel = true;
                    if (drumOwner->fontPath != plan.fontPath || drumOwner->program != plan.program) {
                        warn("Tracks \"" + drumOwner->name + "\" and \"" + plan.name
                             + "\" use different drum kits, but MIDI has one drum channel: both play \""
                             + (drumOwner->presetName.empty() ? std::string("the first kit") : drumOwner->presetName) + "\".");
                    }
                    plan.fontPath = drumOwner->fontPath;
                    plan.font = drumOwner->font;
                    plan.preset = drumOwner->preset;
                    plan.presetName = drumOwner->presetName;
                    plan.bank = drumOwner->bank;
                    plan.program = drumOwner->program;
                } else {
                    drumOwner = &plan;
                }
                continue;
            }
            if (!free.empty()) {
                plan.channel = free.front();
                free.erase(free.begin());
                continue;
            }
            // Out of channels: share one with a track that plays the same instrument
            auto same = std::find_if(plans.begin(), plans.end(), [&plan](const TrackPlan& other) {
                return &other != &plan && !other.drums && !other.sharesChannel && other.fontPath == plan.fontPath
                       && other.bank == plan.bank && other.program == plan.program;
            });
            if (same == plans.end() || &*same >= &plan) {
                result.error = "Too many different instruments: a MIDI file has 15 instrument channels plus one for drums.";
                return result;
            }
            plan.channel = same->channel;
            plan.sharesChannel = true;
            warn("Track \"" + plan.name + "\" shares MIDI channel " + std::to_string(plan.channel + 1) + " with \"" + same->name
                 + "\" (same instrument), so it plays at that track's volume and pan.");
        }
    }

    // --- Trimmed SoundFont: keep each preset's number unless two SoundFonts both use it ---------
    const bool writeSoundFont = options.soundFont != SoundFontMode::None;
    const bool compressed = options.soundFont == SoundFontMode::TrimmedCompressed;
    struct OutPreset {
        std::shared_ptr<SoundFontFile> font;
        size_t index;
        int bank;
        int program;
    };
    std::vector<OutPreset> outPresets;
    if (writeSoundFont) {
        std::map<std::pair<int, int>, std::pair<const SoundFontFile*, size_t> > used;
        for (TrackPlan& plan : plans) {
            if (!plan.font || !plan.preset || plan.sharesChannel) {
                continue;
            }
            const std::pair<const SoundFontFile*, size_t> key { plan.font.get(), *plan.preset };
            auto existing = std::find_if(outPresets.begin(), outPresets.end(), [&key](const OutPreset& p) {
                return p.font.get() == key.first && p.index == key.second;
            });
            if (existing != outPresets.end()) {
                plan.bank = existing->bank;
                plan.program = existing->program;
                continue;
            }
            std::pair<int, int> number { plan.bank, plan.program };
            if (used.count(number) && !plan.drums) {
                // Another SoundFont's instrument has this number: move this one to a free bank
                for (int b = 1; b < 128; ++b) {
                    if (!used.count({ b, plan.program })) {
                        number = { b, plan.program };
                        break;
                    }
                }
            }
            used[number] = key;
            plan.bank = number.first;
            plan.program = number.second;
            outPresets.push_back({ plan.font, *plan.preset, number.first, number.second });
        }
        // Tracks that share a channel follow its owner
        for (TrackPlan& plan : plans) {
            if (plan.sharesChannel) {
                for (const TrackPlan& owner : plans) {
                    if (!owner.sharesChannel && owner.channel == plan.channel) {
                        plan.bank = owner.bank;
                        plan.program = owner.program;
                    }
                }
            }
        }
        if (outPresets.empty()) {
            warn("No instrument could be taken from the SoundFonts, so no .sf2 was written.");
        }
    } else {
        std::set<std::string> distinct;
        for (const TrackPlan& plan : plans) {
            distinct.insert(plan.fontPath);
        }
        if (distinct.size() > 1) {
            warn("The tracks use different SoundFonts; without the trimmed .sf2, one SoundFont plays them all.");
        }
    }

    // Volumes above 0 dB can't be written as CC7: scale all tracks down, report the gain
    double maxVolume = 0.0;
    for (const TrackPlan& plan : plans) {
        maxVolume = std::max(maxVolume, plan.volume);
    }
    const double volumeScale = maxVolume > 1.0 ? 1.0 / maxVolume : 1.0;
    const double gainDb = maxVolume > 1.0 ? 20.0 * std::log10(maxVolume) : 0.0;
    if (maxVolume > 1.0) {
        warn("Track volumes go above 0 dB; the MIDI volumes were scaled down. Play the song "
             + std::to_string(gainDb).substr(0, 4) + " dB louder to match (manifest: gainDb).");
    }

    // --- MIDI -----------------------------------------------------------------------------------
    const auto& signature = ProjectTimeSignature::Get(project);
    const double bpm = signature.GetTempo() > 0.0 ? signature.GetTempo() : 120.0;
    const int upper = signature.GetUpperTimeSignature() > 0 ? signature.GetUpperTimeSignature() : 4;
    const int lower = signature.GetLowerTimeSignature() > 0 ? signature.GetLowerTimeSignature() : 4;
    const int ppq = std::clamp(options.ticksPerQuarter, 24, 960);
    auto toTick = [&](double t) {
        return static_cast<uint32_t>(std::max(0L, std::lround((t - t0) * bpm / 60.0 * ppq)));
    };
    const uint32_t endTick = toTick(t1);

    const fs::path mid = fs::u8path(midPath);
    const std::string base = pathToUtf8(mid.parent_path() / mid.stem());
    const std::string songName = pathToUtf8(mid.stem());

    std::vector<SmfTrack> smf(1);
    SmfTrack& conductor = smf.front();
    conductor.text(0, 0x03, songName);
    conductor.text(0, 0x01, "Made with " + env.generator + " (game music export)");
    conductor.tempo(0, bpm);
    conductor.timeSignature(0, upper, lower);
    const auto& key = ProjectMusicalKey::Get(project);
    if (key.GetTonic() != ProjectMusicalKey::NoKey) {
        conductor.keySignature(0, keySignatureSharps(key.GetTonic(), key.IsMinor()), key.IsMinor());
    }
    conductor.endAt(endTick);

    std::optional<std::pair<double, double> > loop;
    const auto& playRegion = ViewInfo::Get(project).playRegion;
    if (playRegion.Active() && !playRegion.Empty()) {
        const double ls = std::max(t0, playRegion.GetStart());
        const double le = std::min(t1, playRegion.GetEnd());
        if (le > ls) {
            loop = std::make_pair(ls, le);
            conductor.text(toTick(ls), 0x06, "loopStart");
            conductor.text(toTick(le), 0x06, "loopEnd");
        }
    }

    std::set<int> setupChannels;
    for (const TrackPlan& plan : plans) {
        SmfTrack track;
        const int ch = plan.channel;
        track.text(0, 0x03, plan.name);
        if (!plan.presetName.empty()) {
            track.text(0, 0x04, plan.presetName);
        }
        if (!plan.sharesChannel && setupChannels.insert(ch).second) {
            if (!plan.drums) {
                track.controlChange(0, ch, CC_BANK_MSB, plan.bank, SmfTrack::ORDER_SETUP);
                track.controlChange(0, ch, CC_BANK_LSB, 0, SmfTrack::ORDER_SETUP);
            }
            track.programChange(0, ch, plan.program);
            track.controlChange(0, ch, CC_VOLUME, gainToController(plan.volume * volumeScale), SmfTrack::ORDER_SETUP);
            track.controlChange(0, ch, CC_PAN, panToController(plan.pan), SmfTrack::ORDER_SETUP);
            track.controlChange(0, ch, CC_EXPRESSION, 127, SmfTrack::ORDER_SETUP);
        }
        if (loop && &plan == &plans.front()) {
            track.controlChange(toTick(loop->first), ch, CC_LOOP_START, 0);
        }

        // Notes, as NoteTrackSynthSequence plays them
        const double origin = plan.track->GetStartTime();
        Alg_seq& seq = plan.track->GetSeq();
        seq.convert_to_seconds();
        Alg_iterator iter(&seq, false);
        iter.begin();
        while (Alg_event_ptr event = iter.next()) {
            if (!event->is_note()) {
                continue;
            }
            auto* note = static_cast<Alg_note_ptr>(event);
            const double start = origin + note->time;
            if (start < t0 - 1e-9 || start >= t1) {
                continue;
            }
            const double end = std::min(t1, start + std::max(0.01, note->dur));
            const int pitch = std::clamp(static_cast<int>(note->pitch + 0.5), 0, 127);
            const int velocity = std::clamp(static_cast<int>(note->loud + 0.5), 1, 127);
            const uint32_t on = toTick(start);
            track.noteOn(on, ch, pitch, velocity);
            track.noteOff(std::max(on + 1, toTick(end)), ch, pitch);
        }
        iter.end();

        // Loop-box fades as expression (CC11) ramps
        if (!plan.sharesChannel) {
            auto toSpline = [](const std::vector<double>& points) {
                FadeSpline spline;
                spline.count = static_cast<int>(std::min<size_t>(points.size(), FadeSpline::maxPoints));
                for (int i = 0; i < spline.count; ++i) {
                    spline.y[i] = static_cast<float>(points[i]);
                }
                return spline;
            };
            auto ramp = [&](double from, double length, bool fadeIn, const FadeSpline& curve) {
                const int steps = std::max(2, static_cast<int>(std::ceil(length * FADE_STEPS_PER_SECOND)));
                int last = -1;
                for (int i = 0; i < steps; ++i) {
                    const double t = from + length * i / steps;
                    if (t < t0 || t >= t1) {
                        continue;
                    }
                    const double x = static_cast<double>(i) / steps;
                    const int value = gainToController(curve.evaluate(fadeIn ? x : 1.0 - x));
                    if (value != last) {
                        track.controlChange(toTick(t), ch, CC_EXPRESSION, value);
                        last = value;
                    }
                }
                const double after = from + length;
                if (after >= t0 && after < t1) {
                    track.controlChange(toTick(after), ch, CC_EXPRESSION, 127);
                }
            };
            for (const auto& r : MidiLoopRegions::Get(*plan.track).regions) {
                if (r.fadeIn > 0.0) {
                    ramp(r.start, r.fadeIn, true, toSpline(r.fadeInCurve));
                }
                if (r.fadeOut > 0.0) {
                    ramp(r.end - r.fadeOut, r.fadeOut, false, toSpline(r.fadeOutCurve));
                }
            }
        }
        track.endAt(endTick);
        smf.push_back(std::move(track));
    }

    const std::vector<uint8_t> midiBytes = writeSmf(smf, ppq);
    if (!writeFile(midPath, midiBytes.data(), midiBytes.size(), result.error)) {
        return result;
    }
    result.files.push_back(midPath);

    // --- SoundFont and licences -----------------------------------------------------------------
    std::string sf2Path;
    std::string licensePath;
    if (writeSoundFont && !outPresets.empty()) {
        SoundFontSubsetBuilder builder(env.vorbisDecoder);
        if (compressed) {
            if (!env.vorbisEncoder) {
                result.error = "Can't write a compressed SoundFont (no Vorbis encoder).";
                return result;
            }
            builder.setCompressed(env.vorbisEncoder);
        }
        std::vector<std::string> sourceNames;
        std::vector<std::string> copyrights;
        std::set<const SoundFontFile*> seen;
        for (const OutPreset& p : outPresets) {
            builder.addPreset(p.font, p.index, p.bank, p.program);
            if (seen.insert(p.font.get()).second) {
                for (const auto& [path, font] : fonts) {
                    if (font.get() == p.font.get()) {
                        sourceNames.push_back(pathToUtf8(fs::u8path(path).filename()));
                    }
                }
                const std::string copyright = p.font->infoValue("ICOP");
                if (!copyright.empty() && std::find(copyrights.begin(), copyrights.end(), copyright) == copyrights.end()) {
                    copyrights.push_back(copyright);
                }
            }
        }
        auto join = [](const std::vector<std::string>& items, const std::string& sep) {
            std::string s;
            for (const auto& item : items) {
                s += (s.empty() ? "" : sep) + item;
            }
            return s;
        };
        builder.setInfo("INAM", songName + " instruments");
        builder.setInfo("ICOP", join(copyrights, "; "));
        builder.setInfo("ICMT", "The instruments of \"" + songName + "\", taken from " + join(sourceNames, ", ")
                        + ". See the licence file that came with it.");
        builder.setInfo("ISFT", env.generator);

        sf2Path = base + (compressed ? ".sf3" : ".sf2");
        std::string error;
        if (!builder.write(sf2Path, &error)) {
            result.error = "Can't write the SoundFont: " + error;
            return result;
        }
        result.files.push_back(sf2Path);

        // The trimmed SoundFont is a copy of parts of the originals: ship their licences with it
        std::string licenses = "The instruments in " + pathToUtf8(fs::u8path(sf2Path).filename())
                   + " come from these SoundFonts. Their licences apply to it.\n";
        for (const auto& [path, font] : fonts) {
            if (!font || !seen.count(font.get())) {
                continue;
            }
            const fs::path source = fs::u8path(path);
            licenses += "\n==== " + pathToUtf8(source.filename()) + " ====\n";
            for (const char* id : { "INAM", "IENG", "ICOP", "ICMT" }) {
                const std::string value = font->infoValue(id);
                if (!value.empty()) {
                    licenses += std::string(id) + ": " + value + "\n";
                }
            }
            const auto files = licenseFiles(source);
            if (files.empty()) {
                licenses += "(No licence file was found next to this SoundFont: check its terms before you ship it.)\n";
                warn("No licence file found for " + pathToUtf8(source.filename()) + ": check its terms before shipping it.");
            }
            for (const auto& file : files) {
                licenses += "\n--- " + pathToUtf8(file.filename()) + " ---\n" + readTextFile(file) + "\n";
            }
        }
        licensePath = base + ".soundfont-license.txt";
        if (!writeFile(licensePath, licenses.data(), licenses.size(), result.error)) {
            return result;
        }
        result.files.push_back(licensePath);
    }

    // --- Manifest -------------------------------------------------------------------------------
    QJsonObject manifest;
    manifest["format"] = "daw-game-music";
    manifest["version"] = 1;
    manifest["generator"] = QString::fromStdString(env.generator);
    manifest["midi"] = QString::fromStdString(pathToUtf8(mid.filename()));
    manifest["soundFont"] = sf2Path.empty() ? QJsonValue() : QJsonValue(QString::fromStdString(pathToUtf8(fs::u8path(sf2Path).filename())));
    manifest["soundFontFormat"] = sf2Path.empty() ? QJsonValue() : QJsonValue(compressed ? "sf3" : "sf2");
    if (!licensePath.empty()) {
        manifest["soundFontLicense"] = QString::fromStdString(pathToUtf8(fs::u8path(licensePath).filename()));
    }
    manifest["durationSeconds"] = t1 - t0;
    manifest["ticksPerQuarter"] = ppq;
    manifest["lengthTicks"] = static_cast<qint64>(endTick);
    manifest["tempoBpm"] = bpm;
    manifest["timeSignature"] = QJsonArray { upper, lower };
    if (key.GetTonic() != ProjectMusicalKey::NoKey) {
        manifest["key"] = QString("%1 %2").arg(NOTE_NAMES[key.GetTonic()], key.IsMinor() ? "minor" : "major");
    }
    manifest["gainDb"] = gainDb;
    if (loop) {
        QJsonObject l;
        l["startSeconds"] = loop->first - t0;
        l["endSeconds"] = loop->second - t0;
        l["startTick"] = static_cast<qint64>(toTick(loop->first));
        l["endTick"] = static_cast<qint64>(toTick(loop->second));
        l["markers"] = "Marker meta events \"loopStart\"/\"loopEnd\" and controller 111 at the loop start";
        manifest["loop"] = l;
    } else {
        manifest["loop"] = QJsonValue();
    }
    QJsonArray channels;
    for (const TrackPlan& plan : plans) {
        QJsonObject c;
        c["track"] = QString::fromStdString(plan.name);
        c["channel"] = plan.channel + 1;
        c["drums"] = plan.drums;
        c["bank"] = plan.drums ? 128 : plan.bank;
        c["program"] = plan.program;
        c["instrument"] = QString::fromStdString(plan.presetName);
        c["sourceSoundFont"] = plan.fontPath.empty() ? QJsonValue()
                               : QJsonValue(QString::fromStdString(pathToUtf8(fs::u8path(plan.fontPath).filename())));
        c["volume"] = plan.volume;
        c["pan"] = plan.pan;
        c["sharesChannel"] = plan.sharesChannel;
        channels.append(c);
    }
    manifest["channels"] = channels;
    QJsonArray warnings;
    for (const auto& w : result.warnings) {
        warnings.append(QString::fromStdString(w));
    }
    manifest["warnings"] = warnings;
    const char* players = compressed
                          ? "Play the .mid with the .sf3 in a synth that reads compressed SoundFonts: FluidSynth, SpessaSynth (web), "
                            "TinySoundFont built with stb_vorbis. For MeltySynth/RustySynth or Godot MIDI players, export a .sf2 instead."
                          : sf2Path.empty()
                          ? "Play the .mid with any General MIDI SoundFont in a SoundFont synth: FluidSynth, TinySoundFont, MeltySynth "
                            "(C#: Unity/MonoGame/Godot .NET), RustySynth (Rust/Bevy), SpessaSynth (web), Godot MIDI Player."
                          : "Play the .mid with the .sf2 in any SoundFont 2 synth: FluidSynth, TinySoundFont, MeltySynth (C#: Unity/"
                            "MonoGame/Godot .NET), RustySynth (Rust/Bevy), SpessaSynth (web), Godot MIDI Player.";
    manifest["notes"] = QString(players) + " Track effects aren't included; the synth's own reverb/chorus applies.";

    const QByteArray json = QJsonDocument(manifest).toJson(QJsonDocument::Indented);
    const std::string jsonPath = base + ".json";
    if (!writeFile(jsonPath, json.constData(), static_cast<size_t>(json.size()), result.error)) {
        return result;
    }
    result.files.push_back(jsonPath);

    result.ok = true;
    return result;
}
