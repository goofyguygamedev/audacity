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
#include <limits>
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
#include "au3-components/EffectAutomationParameters.h"
#include "au3-components/EffectInterface.h"
#include "au3-realtime-effects/EffectCurveSchedule.h"
#include "au3-realtime-effects/RealtimeEffectList.h"
#include "au3-realtime-effects/RealtimeEffectState.h"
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
constexpr int CC_REVERB_SEND = 91;
constexpr int CC_CHORUS_SEND = 93;
constexpr double BAKE_SIZE_WARNING_BYTES = 200.0 * 1024 * 1024;
constexpr size_t BAKE_POLYPHONY_WARNING = 64;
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

//! A note as NoteTrackSynthSequence plays it, inside the export range
struct PlanNote {
    double start = 0.0;
    double end = 0.0;
    int pitch = 60;
    int velocity = 100;
    int variant = -1;      //!< baked variant (index into the baked list), -1 = the dry instrument
    size_t bucket = 0;     //!< baked: length bucket
};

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
    std::vector<PlanNote> notes;
    bool baked = false;             //!< some notes play baked instruments
    double bakeGain = 1.0;          //!< its baked samples were scaled by this to fit 16 bits
};

//! A baked instrument (variant) in the output SoundFont
struct BakedOut {
    std::shared_ptr<SoundFontFile> font;   //!< one preset per used length bucket
    std::shared_ptr<SoundFontFile> source; //!< the SoundFont it was made from (licence)
    std::vector<size_t> presetBuckets;
    std::vector<double> holds;             //!< per bucket
    bool drums = false;
    int bank = 0;                          //!< in the output
    std::vector<int> programs;             //!< in the output, per preset
    std::vector<std::string> tracks;
    std::string instrument;
    std::vector<std::string> effects;
    std::vector<std::pair<std::string, float> > curveAmounts;
    std::map<BakeShape, double> shapeSeconds;
    size_t samples = 0;
    size_t bytes = 0;
    double seconds = 0.0;
    size_t noteCount = 0;
    int effectStages = 0;
    int expectedStages = 0;

    int programFor(size_t bucket) const
    {
        for (size_t i = 0; i < presetBuckets.size(); ++i) {
            if (presetBuckets[i] == bucket) {
                return programs[i];
            }
        }
        return programs.empty() ? 0 : programs.front();
    }
};

std::string effectName(RealtimeEffectState& state)
{
    if (const EffectInstanceFactory* effect = state.GetEffect()) {
        const std::string name = effect->GetSymbol().Translation().ToStdString(wxConvUTF8);
        if (!name.empty()) {
            return name;
        }
    }
    return state.GetID().ToStdString(wxConvUTF8);
}

//! What makes two effects sound the same: the plugin and its settings
std::string effectKey(RealtimeEffectState& state)
{
    std::string key = state.GetID().ToStdString(wxConvUTF8);
    if (const EffectInstanceFactory* effect = state.GetEffect()) {
        CommandParameters parms;
        if (effect->SaveSettings(state.GetSettings(), parms)) {
            wxString text;
            parms.GetParameters(text);
            key += "{" + text.ToStdString(wxConvUTF8) + "}";
        }
    }
    return key;
}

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

    const bool writeSoundFont = options.soundFont != SoundFontMode::None;
    const bool compressed = options.soundFont == SoundFontMode::TrimmedCompressed;

    // --- Notes, as NoteTrackSynthSequence plays them ---------------------------------------------
    for (TrackPlan& plan : plans) {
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
            PlanNote n;
            n.start = start;
            n.end = std::min(t1, start + std::max(0.01, note->dur));
            n.pitch = std::clamp(static_cast<int>(note->pitch + 0.5), 0, 127);
            n.velocity = std::clamp(static_cast<int>(note->loud + 0.5), 1, 127);
            plan.notes.push_back(n);
        }
        iter.end();
    }

    // --- Baked effects (TASK-0023): render effect variants into extra instruments ---------------
    std::vector<BakedOut> baked;
    std::vector<std::string> bakeNotBaked; // tracks with effects that couldn't be baked
    BakeDetailSettings bakeDetail = bakeDetailSettings(options.bakeDetail);
    int bakeCurveLevels = 0;
    size_t bakePeakVoices = 0;
    if (options.bakeEffects && writeSoundFont) {
        // Master effects run on every baked note (after the track's own)
        std::vector<std::shared_ptr<RealtimeEffectState> > masterStates;
        if (options.includeMasterEffects) {
            auto& list = RealtimeEffectList::Get(const_cast<AudacityProject&>(project));
            if (list.IsActive()) {
                for (size_t i = 0; i < list.GetStatesCount(); ++i) {
                    auto state = list.GetStateAt(i);
                    if (state && state->IsEnabled() && !state->IsCurveDriven() && state->GetEffect()) {
                        masterStates.push_back(state);
                    }
                }
            }
        }

        struct Candidate {
            size_t plan = 0;
            std::vector<std::shared_ptr<RealtimeEffectState> > states;
            std::vector<bool> curve;
            std::vector<size_t> curveStates;   //!< indices into `states` of the curve-driven ones
            std::vector<std::string> names;
        };
        std::vector<Candidate> candidates;
        std::vector<BakeTrackInfo> infos;
        for (size_t pi = 0; pi < plans.size(); ++pi) {
            TrackPlan& plan = plans[pi];
            Candidate c;
            c.plan = pi;
            auto& list = RealtimeEffectList::Get(const_cast<NoteTrack&>(*plan.track));
            if (list.IsActive()) {
                for (size_t i = 0; i < list.GetStatesCount(); ++i) {
                    auto state = list.GetStateAt(i);
                    if (state && state->IsEnabled() && state->GetEffect()) {
                        c.states.push_back(state);
                        c.curve.push_back(state->IsCurveDriven());
                    }
                }
            }
            for (const auto& state : masterStates) {
                c.states.push_back(state);
                c.curve.push_back(false);
            }
            if (c.states.empty() || plan.notes.empty()) {
                continue;
            }
            const bool channelShared = std::any_of(plans.begin(), plans.end(), [&](const TrackPlan& other) {
                return &other != &plan && other.channel == plan.channel;
            });
            if (!plan.font || !plan.preset || channelShared) {
                bakeNotBaked.push_back(plan.name);
                warn("Track \"" + plan.name + "\": its effects can't be baked ("
                     + (channelShared ? std::string("it shares MIDI channel ") + std::to_string(plan.channel + 1) + " with another track"
                                      : std::string("its instrument couldn't be read")) + "), so it plays without them.");
                continue;
            }
            BakeTrackInfo info;
            info.name = plan.name;
            info.groupKey = plan.fontPath + "|" + std::to_string(*plan.preset) + (plan.drums ? "|drums" : "");
            for (size_t i = 0; i < c.states.size(); ++i) {
                c.names.push_back(effectName(*c.states[i]));
                info.groupKey += "|" + effectKey(*c.states[i]) + (c.curve[i] ? "~curve" : "");
                if (c.curve[i]) {
                    c.curveStates.push_back(i);
                } else {
                    info.hasStaticEffects = true;
                }
            }
            info.curveEffects = c.curveStates.size();
            candidates.push_back(std::move(c));
            infos.push_back(std::move(info));
        }

        // Each note of a candidate: its curve amounts at its start
        std::vector<BakeNote> bakeNotes;
        std::vector<std::pair<size_t, size_t> > noteRefs; // (plan, note index)
        for (size_t ci = 0; ci < candidates.size(); ++ci) {
            const Candidate& c = candidates[ci];
            for (size_t ni = 0; ni < plans[c.plan].notes.size(); ++ni) {
                BakeNote bn;
                bn.track = ci;
                for (size_t si : c.curveStates) {
                    const auto schedule = c.states[si]->GetCurveSchedule();
                    bn.curveAmounts.push_back(schedule ? schedule->GainAt(plans[c.plan].notes[ni].start) : 0.0f);
                }
                bakeNotes.push_back(std::move(bn));
                noteRefs.emplace_back(c.plan, ni);
            }
        }

        const BakePlan bakePlan = planBake(infos, bakeNotes, std::clamp(options.maxBakedInstruments, 1, 32));
        bakeCurveLevels = bakePlan.curveLevels;
        for (const auto& w : bakePlan.warnings) {
            warn(w);
        }

        // Shapes per variant
        struct Request {
            BakeVariantRequest request;
            std::set<BakeShape> shapes;
            std::map<int, std::pair<long, int> > layerSums; // layer -> (velocity sum, count)
            std::vector<double> holds;
        };
        std::vector<Request> requests(bakePlan.variants.size());
        const int layers = bakeDetail.velocityLayers;
        // Drum kits: one length (most drum sounds ignore the note-off): the group's median note length
        std::map<std::string, std::vector<double> > drumHolds;
        for (size_t v = 0; v < bakePlan.variants.size(); ++v) {
            const TrackPlan& plan = plans[candidates[bakePlan.variants[v].firstTrack].plan];
            if (plan.drums) {
                std::vector<double> lengths;
                for (size_t k = 0; k < bakeNotes.size(); ++k) {
                    if (bakePlan.noteVariant[k] >= 0 && infos[bakeNotes[k].track].groupKey == bakePlan.variants[v].groupKey) {
                        const PlanNote& n = plans[noteRefs[k].first].notes[noteRefs[k].second];
                        lengths.push_back(n.end - n.start);
                    }
                }
                std::sort(lengths.begin(), lengths.end());
                const double median = lengths.empty() ? 0.25 : lengths[lengths.size() / 2];
                drumHolds[bakePlan.variants[v].groupKey] = { std::clamp(median, 0.05, 2.0) };
            }
        }
        size_t tooLong = 0;
        for (size_t k = 0; k < bakeNotes.size(); ++k) {
            const int v = bakePlan.noteVariant[k];
            if (v < 0) {
                continue;
            }
            Request& r = requests[static_cast<size_t>(v)];
            const auto& groupKey = bakePlan.variants[static_cast<size_t>(v)].groupKey;
            const auto drum = drumHolds.find(groupKey);
            r.holds = drum != drumHolds.end() ? drum->second : bakeDetail.holdSeconds;
            PlanNote& n = plans[noteRefs[k].first].notes[noteRefs[k].second];
            const double length = n.end - n.start;
            n.variant = v;
            n.bucket = lengthBucket(r.holds, length);
            if (drum == drumHolds.end() && length > r.holds.back() * 1.25) {
                ++tooLong;
            }
            const int layer = velocityLayer(n.velocity, layers);
            r.shapes.insert({ n.pitch, layer, n.bucket });
            auto& sum = r.layerSums[layer];
            sum.first += n.velocity;
            ++sum.second;
        }
        if (tooLong > 0) {
            warn(std::to_string(tooLong) + " baked note" + (tooLong == 1 ? " is" : "s are") + " longer than "
                 + std::to_string(bakeDetail.holdSeconds.back()).substr(0, 4)
                 + " s and end there. Choose Detail: Precise for longer notes.");
        }

        // Render group by group (same instrument and effects): one SoundFont per variant
        size_t totalShapes = 0;
        for (const Request& r : requests) {
            totalShapes += r.shapes.size();
        }
        size_t doneShapes = 0;
        auto step = [&]() {
            ++doneShapes;
            return !options.progress || options.progress(totalShapes ? static_cast<double>(doneShapes) / totalShapes : 1.0);
        };
        BakeCalibrator calibrator(bakeDetail.sampleRate);
        std::vector<int> variantOut(bakePlan.variants.size(), -1);
        std::set<std::string> doneGroups;
        for (size_t v = 0; v < bakePlan.variants.size(); ++v) {
            const std::string groupKey = bakePlan.variants[v].groupKey;
            if (!doneGroups.insert(groupKey).second) {
                continue;
            }
            const Candidate& c = candidates[bakePlan.variants[v].firstTrack];
            TrackPlan& owner = plans[c.plan];
            const auto& preset = owner.font->presets()[*owner.preset];

            BakeGroupInput input;
            input.soundFontPath = owner.fontPath;
            input.bank = preset.bank;
            input.program = preset.program;
            input.instrumentName = preset.name;
            input.states = c.states;
            input.curveDriven = c.curve;
            input.detail = bakeDetail;
            input.tailSeconds = std::clamp(options.tailSeconds, 0.5, 30.0);

            std::vector<size_t> members;
            std::vector<BakeVariantRequest> reqs;
            for (size_t w = v; w < bakePlan.variants.size(); ++w) {
                if (bakePlan.variants[w].groupKey != groupKey) {
                    continue;
                }
                members.push_back(w);
                Request& r = requests[w];
                input.detail.holdSeconds = r.holds;
                BakeVariantRequest req;
                req.shapes.assign(r.shapes.begin(), r.shapes.end());
                for (const auto& [layer, sum] : r.layerSums) {
                    req.layerVelocity[layer] = static_cast<int>(std::lround(static_cast<double>(sum.first) / std::max(1, sum.second)));
                }
                std::vector<float> amounts(c.states.size(), 1.0f);
                for (size_t k = 0; k < c.curveStates.size(); ++k) {
                    amounts[c.curveStates[k]] = curveLevelAmount(bakePlan.variants[w].levels[k], bakePlan.curveLevels);
                }
                req.amounts = amounts;
                std::string shortName = preset.name.substr(0, 10);
                req.presetName = shortName + " fx" + std::to_string(w + 1);
                reqs.push_back(std::move(req));
            }

            BakeGroupResult group = renderBakeGroup(input, reqs, calibrator, step);
            if (group.cancelled) {
                result.cancelled = true;
                result.error = "Export cancelled.";
                return result;
            }
            if (!group.ok) {
                warn("Track \"" + owner.name + "\": its effects couldn't be baked (" + group.error + "), so it plays without them.");
                continue;
            }
            for (size_t m = 0; m < members.size(); ++m) {
                const size_t w = members[m];
                BakedVariant& bv = group.variants[m];
                BakedOut out;
                out.font = bv.font;
                out.source = owner.font;
                out.presetBuckets = bv.presetBuckets;
                out.holds = input.detail.holdSeconds;
                out.drums = owner.drums;
                out.instrument = preset.name;
                out.shapeSeconds = std::move(bv.shapeSeconds);
                out.samples = bv.samples;
                out.bytes = bv.bytes;
                out.seconds = bv.seconds;
                out.noteCount = bakePlan.variants[w].noteCount;
                out.effectStages = bv.effectStages;
                for (size_t k = 0; k < c.states.size(); ++k) {
                    if (!c.curve[k] || reqs[m].amounts[k] > 0.0f) {
                        ++out.expectedStages;
                        out.effects.push_back(c.names[k]);
                    }
                }
                for (size_t k = 0; k < c.curveStates.size(); ++k) {
                    out.curveAmounts.emplace_back(c.names[c.curveStates[k]], reqs[m].amounts[c.curveStates[k]]);
                }
                if (out.effectStages < out.expectedStages) {
                    warn("Baked instrument \"" + reqs[m].presetName + "\": " + std::to_string(out.expectedStages - out.effectStages)
                         + " of its effects couldn't be run, so they aren't in it.");
                }
                variantOut[w] = static_cast<int>(baked.size());
                baked.push_back(std::move(out));
            }
            // Every track of the group: its baked samples were scaled by the group's gain
            for (size_t ci = 0; ci < candidates.size(); ++ci) {
                if (infos[ci].groupKey == groupKey) {
                    plans[candidates[ci].plan].bakeGain = group.gainScale;
                }
            }
        }

        // Notes -> output variants; tracks whose variants failed play dry
        for (TrackPlan& plan : plans) {
            for (PlanNote& n : plan.notes) {
                if (n.variant >= 0) {
                    n.variant = variantOut[static_cast<size_t>(n.variant)];
                }
                if (n.variant >= 0) {
                    plan.baked = true;
                    auto& out = baked[static_cast<size_t>(n.variant)];
                    if (std::find(out.tracks.begin(), out.tracks.end(), plan.name) == out.tracks.end()) {
                        out.tracks.push_back(plan.name);
                    }
                }
            }
            if (plan.baked && plan.bakeGain > 0.0 && plan.bakeGain < 1.0) {
                // Baked samples are quieter by bakeGain: louder channel volume, dry notes softer (velocity)
                plan.volume /= plan.bakeGain;
            }
        }

        // Size and how many baked notes ring at once (their tails overlap the next notes)
        double bytes = 0.0;
        std::vector<std::pair<double, int> > edges;
        for (const BakedOut& b : baked) {
            bytes += static_cast<double>(b.bytes);
        }
        for (const TrackPlan& plan : plans) {
            for (const PlanNote& n : plan.notes) {
                if (n.variant < 0) {
                    continue;
                }
                const BakedOut& b = baked[static_cast<size_t>(n.variant)];
                double length = n.end - n.start;
                for (const auto& [shape, seconds] : b.shapeSeconds) {
                    if (shape.pitch == n.pitch && shape.bucket == n.bucket) {
                        length = seconds;
                        break;
                    }
                }
                edges.emplace_back(n.start, 1);
                edges.emplace_back(n.start + length, -1);
            }
        }
        std::sort(edges.begin(), edges.end());
        int ringing = 0;
        size_t peakRinging = 0;
        for (const auto& e : edges) {
            ringing += e.second;
            peakRinging = std::max(peakRinging, static_cast<size_t>(std::max(0, ringing)));
        }
        bakePeakVoices = peakRinging;
        if (bytes > BAKE_SIZE_WARNING_BYTES) {
            warn("The baked instruments are " + std::to_string(static_cast<long>(bytes / (1024 * 1024)))
                 + " MB. Choose Detail: Compact, the compressed .sf3, or fewer baked instruments for a smaller file.");
        }
        if (peakRinging > BAKE_POLYPHONY_WARNING) {
            warn("Up to " + std::to_string(peakRinging) + " baked notes ring at once (their effect tails overlap). Give the game's "
                 "synth enough voices (stereo notes use two each; FluidSynth's default is 256).");
        }
    } else if (options.bakeEffects) {
        warn("\"Export effects\" needs a SoundFont to put the baked instruments in (Instruments: None was chosen).");
    }

    // --- Trimmed SoundFont: keep each preset's number unless two SoundFonts both use it ---------
    struct OutPreset {
        std::shared_ptr<SoundFontFile> font;
        size_t index;
        int bank;
        int program;
        std::shared_ptr<SoundFontFile> source; //!< whose licence covers it (a baked instrument's original)
    };
    std::vector<OutPreset> outPresets;
    if (writeSoundFont) {
        std::map<std::pair<int, int>, std::pair<const SoundFontFile*, size_t> > used;
        for (TrackPlan& plan : plans) {
            if (!plan.font || !plan.preset || plan.sharesChannel) {
                continue;
            }
            if (plan.baked && std::none_of(plan.notes.begin(), plan.notes.end(), [](const PlanNote& n) { return n.variant < 0; })) {
                continue; // every note plays a baked instrument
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
            outPresets.push_back({ plan.font, *plan.preset, number.first, number.second, plan.font });
        }
        // Baked instruments: a free bank each (programs = length buckets); drum kits: free programs in bank 128
        for (BakedOut& b : baked) {
            const int count = static_cast<int>(b.presetBuckets.size());
            b.programs.clear();
            if (b.drums) {
                b.bank = 128;
                for (int p = 127; p >= 0 && static_cast<int>(b.programs.size()) < count; --p) {
                    if (!used.count({ 128, p })) {
                        b.programs.push_back(p);
                    }
                }
            } else {
                for (int bank = 127; bank >= 1; --bank) {
                    bool free = true;
                    for (int p = 0; p < count && free; ++p) {
                        free = !used.count({ bank, p });
                    }
                    if (free) {
                        b.bank = bank;
                        for (int p = 0; p < count; ++p) {
                            b.programs.push_back(p);
                        }
                        break;
                    }
                }
            }
            if (static_cast<int>(b.programs.size()) < count) {
                result.error = "Too many baked instruments for one SoundFont: lower \"Max baked instruments\" or the Detail.";
                return result;
            }
            for (int i = 0; i < count; ++i) {
                used[{ b.bank, b.programs[static_cast<size_t>(i)] }] = { b.font.get(), static_cast<size_t>(i) };
                outPresets.push_back({ b.font, static_cast<size_t>(i), b.bank, b.programs[static_cast<size_t>(i)], b.source });
            }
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
        // The instrument a note plays: the dry one, or a baked variant's preset for its length
        auto target = [&](const PlanNote& n) -> std::pair<int, int> {
            if (n.variant >= 0) {
                const BakedOut& b = baked[static_cast<size_t>(n.variant)];
                return { b.bank, b.programFor(n.bucket) };
            }
            return { plan.bank, plan.program };
        };
        std::pair<int, int> current { plan.bank, plan.program };
        if (plan.baked && !plan.notes.empty()) {
            current = target(plan.notes.front());
        }
        if (!plan.sharesChannel && setupChannels.insert(ch).second) {
            if (!plan.drums) {
                track.controlChange(0, ch, CC_BANK_MSB, current.first, SmfTrack::ORDER_SETUP);
                track.controlChange(0, ch, CC_BANK_LSB, 0, SmfTrack::ORDER_SETUP);
            }
            track.programChange(0, ch, current.second);
            track.controlChange(0, ch, CC_VOLUME, gainToController(plan.volume * volumeScale), SmfTrack::ORDER_SETUP);
            track.controlChange(0, ch, CC_PAN, panToController(plan.pan), SmfTrack::ORDER_SETUP);
            track.controlChange(0, ch, CC_EXPRESSION, 127, SmfTrack::ORDER_SETUP);
            if (plan.baked) {
                // The baked notes have the synth's reverb and chorus in them already
                track.controlChange(0, ch, CC_REVERB_SEND, 0, SmfTrack::ORDER_SETUP);
                track.controlChange(0, ch, CC_CHORUS_SEND, 0, SmfTrack::ORDER_SETUP);
            }
        }
        if (loop && &plan == &plans.front()) {
            track.controlChange(toTick(loop->first), ch, CC_LOOP_START, 0);
        }

        if (!plan.baked) {
            for (const PlanNote& n : plan.notes) {
                const uint32_t on = toTick(n.start);
                track.noteOn(on, ch, n.pitch, n.velocity);
                track.noteOff(std::max(on + 1, toTick(n.end)), ch, n.pitch);
            }
        } else {
            // Baked: before a note that needs another preset (variant or length), switch to it; notes of
            // one tick are grouped by preset so a switch only affects the notes after it
            std::vector<size_t> order(plan.notes.size());
            for (size_t i = 0; i < order.size(); ++i) {
                order[i] = i;
            }
            std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                const uint32_t ta = toTick(plan.notes[a].start);
                const uint32_t tb = toTick(plan.notes[b].start);
                return ta != tb ? ta < tb : target(plan.notes[a]) < target(plan.notes[b]);
            });
            const double dryScale = std::sqrt(std::clamp(plan.bakeGain, 1e-4, 1.0)); // velocity^2 = gain
            uint32_t lastTick = std::numeric_limits<uint32_t>::max();
            int slot = 0;
            bool noteAtTick = false;
            for (size_t i : order) {
                const PlanNote& n = plan.notes[i];
                const uint32_t on = toTick(n.start);
                if (on != lastTick) {
                    lastTick = on;
                    slot = 0;
                    noteAtTick = false;
                }
                const auto want = target(n);
                if (want != current) {
                    if (noteAtTick) {
                        ++slot;
                    }
                    const int switchOrder = SmfTrack::ORDER_NOTE_SWITCH + 2 * slot;
                    if (!plan.drums && want.first != current.first) {
                        track.controlChange(on, ch, CC_BANK_MSB, want.first, switchOrder);
                        track.controlChange(on, ch, CC_BANK_LSB, 0, switchOrder);
                    }
                    track.programChange(on, ch, want.second, switchOrder);
                    current = want;
                }
                noteAtTick = true;
                double end = n.end;
                int velocity = n.velocity;
                if (n.variant >= 0) {
                    // The baked sample has the note's length in it; the note-off starts its long release
                    // exactly where it was measured, unless the same key is played again first
                    const BakedOut& b = baked[static_cast<size_t>(n.variant)];
                    end = n.start + b.holds[std::min(n.bucket, b.holds.size() - 1)];
                    for (const PlanNote& other : plan.notes) {
                        if (other.pitch == n.pitch && other.start > n.start + 1e-9 && other.start < end) {
                            end = other.start;
                        }
                    }
                    end = std::min(end, t1);
                } else {
                    velocity = std::clamp(static_cast<int>(std::lround(n.velocity * dryScale)), 1, 127);
                }
                track.noteOn(on, ch, n.pitch, velocity, SmfTrack::ORDER_NOTE_SWITCH + 2 * slot + 1);
                track.noteOff(std::max(on + 1, toTick(end)), ch, n.pitch);
            }
        }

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
            if (p.source && seen.insert(p.source.get()).second) {
                for (const auto& [path, font] : fonts) {
                    if (font.get() == p.source.get()) {
                        sourceNames.push_back(pathToUtf8(fs::u8path(path).filename()));
                    }
                }
                const std::string copyright = p.source->infoValue("ICOP");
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
                        + (baked.empty() ? std::string() : std::string(" (some with the song's effects baked in)"))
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
        c["baked"] = plan.baked;
        channels.append(c);
    }
    manifest["channels"] = channels;
    if (options.bakeEffects) {
        QJsonObject be;
        be["enabled"] = writeSoundFont;
        be["detail"] = options.bakeDetail == BakeDetail::Compact ? "compact" : options.bakeDetail == BakeDetail::Precise ? "precise" : "balanced";
        be["maxBakedInstruments"] = std::clamp(options.maxBakedInstruments, 1, 32);
        be["tailSeconds"] = options.tailSeconds;
        be["includesMasterEffects"] = options.includeMasterEffects;
        be["sampleRate"] = bakeDetail.sampleRate;
        if (bakeCurveLevels > 0) {
            be["curveSteps"] = bakeCurveLevels;
        }
        double totalBytes = 0.0;
        QJsonArray variants;
        for (const BakedOut& b : baked) {
            QJsonObject v;
            QJsonArray tracksJson;
            for (const auto& t : b.tracks) {
                tracksJson.append(QString::fromStdString(t));
            }
            v["tracks"] = tracksJson;
            v["instrument"] = QString::fromStdString(b.instrument);
            QJsonArray effects;
            for (const auto& e : b.effects) {
                effects.append(QString::fromStdString(e));
            }
            v["effects"] = effects;
            QJsonObject curves;
            for (const auto& [name, amount] : b.curveAmounts) {
                curves[QString::fromStdString(name)] = amount;
            }
            if (!b.curveAmounts.empty()) {
                v["curveAmounts"] = curves;
            }
            v["drums"] = b.drums;
            v["bank"] = b.bank;
            QJsonArray programs;
            for (size_t i = 0; i < b.programs.size(); ++i) {
                QJsonObject p;
                p["program"] = b.programs[i];
                p["holdSeconds"] = b.holds[std::min(b.presetBuckets[i], b.holds.size() - 1)];
                programs.append(p);
            }
            v["programs"] = programs;
            v["notes"] = static_cast<qint64>(b.noteCount);
            v["samples"] = static_cast<qint64>(b.samples);
            v["seconds"] = b.seconds;
            v["bytes"] = static_cast<qint64>(b.bytes);
            totalBytes += static_cast<double>(b.bytes);
            variants.append(v);
        }
        be["instruments"] = variants;
        be["bytes"] = totalBytes;
        be["peakRingingNotes"] = static_cast<qint64>(bakePeakVoices);
        QJsonArray notBaked;
        for (const auto& t : bakeNotBaked) {
            notBaked.append(QString::fromStdString(t));
        }
        be["notBaked"] = notBaked;
        be["how"] = "Each baked instrument is a bank of presets, one per note length (program = length bucket); the MIDI "
                    "switches bank/program before notes that need another one. Every note shape the song uses was "
                    "rendered with the track's instrument and effects (velocity ranges = loudness layers), so the "
                    "effect tail is in the sample and rings out after the note-off. Baked channels set reverb/chorus "
                    "sends (CC91/CC93) to 0 because the samples already have them.";
        manifest["bakedEffects"] = be;
    }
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
    manifest["notes"] = QString(players)
                        + (baked.empty()
                           ? " Track effects aren't included; the synth's own reverb/chorus applies."
                           : " Track effects are baked into extra instruments (see bakedEffects). Effects are applied per note: "
                             "distortion and compressors act on single notes rather than chords or the mix, and tremolo, auto pan, "
                             "chorus or Orbit restart on every note. Tails don't wrap around a loop point.");

    const QByteArray json = QJsonDocument(manifest).toJson(QJsonDocument::Indented);
    const std::string jsonPath = base + ".json";
    if (!writeFile(jsonPath, json.constData(), static_cast<size_t>(json.size()), result.error)) {
        return result;
    }
    result.files.push_back(jsonPath);

    result.ok = true;
    return result;
}
