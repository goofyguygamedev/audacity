/*
* Audacity: A Digital Audio Editor
*
* daw/main: see effectbake.h
*/
#include "effectbake.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>

#include "au3-note-track/LiveEffectChain.h"
#include "au3-note-track/NoteTrackSynth.h"

#include "../sf2writer.h"

using namespace au::miditrack::gameexport;
namespace fs = std::filesystem;
namespace sf2 = au::miditrack::sf2;

namespace {
constexpr double PI = 3.14159265358979323846;
constexpr int CALIBRATION_KEY = 69;            // A4 = 440 Hz: the calibration tone plays at its own pitch
constexpr double CALIBRATION_AMPLITUDE = 0.5;
constexpr double CALIBRATION_SECONDS = 2.5;
constexpr int16_t LONG_RELEASE = 8000;         // timecents: the longest release (~100 s)
constexpr double MAX_RELEASE_BOOST_DB = 30.0;
constexpr float TAIL_FLOOR = 0.001f;           // -60 dB below the note's peak counts as silence
constexpr double QUIET_STOP_SECONDS = 0.3;
constexpr float PEAK_LIMIT = 0.98f;
constexpr size_t BLOCK = 1024;
constexpr int CC_REVERB_SEND = 91;
constexpr int CC_CHORUS_SEND = 93;

double rms(const std::vector<float>& v, size_t from, size_t to)
{
    to = std::min(to, v.size());
    if (from >= to) {
        return 0.0;
    }
    double sum = 0.0;
    for (size_t i = from; i < to; ++i) {
        sum += static_cast<double>(v[i]) * v[i];
    }
    return std::sqrt(sum / static_cast<double>(to - from));
}

std::string holdText(double seconds)
{
    char buf[32];
    std::snprintf(buf, sizeof(buf), seconds < 1.0 ? "%.2fs" : "%.1fs", seconds);
    return buf;
}
}

// ---- Settings and quantizing ------------------------------------------------------------------------

BakeDetailSettings au::miditrack::gameexport::bakeDetailSettings(BakeDetail detail)
{
    BakeDetailSettings s;
    switch (detail) {
    case BakeDetail::Compact:
        s.holdSeconds = { 0.15, 0.4, 1.0, 2.5, 6.0 };
        s.velocityLayers = 2;
        s.sampleRate = 32000.0;
        break;
    case BakeDetail::Precise: {
        // 12 steps from 0.06 s to 12 s, evenly spaced on a log scale
        const double ratio = std::pow(12.0 / 0.06, 1.0 / 11.0);
        double h = 0.06;
        for (int i = 0; i < 12; ++i, h *= ratio) {
            s.holdSeconds.push_back(std::round(h * 1000.0) / 1000.0);
        }
        s.velocityLayers = 8;
        s.sampleRate = 44100.0;
        break;
    }
    case BakeDetail::Balanced:
    default:
        s.holdSeconds = { 0.1, 0.2, 0.35, 0.6, 1.0, 1.6, 2.5, 4.0, 8.0 };
        s.velocityLayers = 4;
        s.sampleRate = 44100.0;
        break;
    }
    return s;
}

size_t au::miditrack::gameexport::lengthBucket(const std::vector<double>& holds, double seconds)
{
    if (holds.empty()) {
        return 0;
    }
    const double x = std::log(std::max(seconds, 1e-4));
    size_t best = 0;
    double bestDistance = std::numeric_limits<double>::max();
    for (size_t i = 0; i < holds.size(); ++i) {
        const double d = std::abs(std::log(std::max(holds[i], 1e-4)) - x);
        if (d < bestDistance - 1e-12) {
            bestDistance = d;
            best = i;
        }
    }
    return best;
}

int au::miditrack::gameexport::velocityLayer(int velocity, int layers)
{
    layers = std::max(1, layers);
    const int v = std::clamp(velocity, 1, 127);
    for (int l = 0; l < layers; ++l) {
        if (v <= velocityLayerRange(l, layers).second) {
            return l;
        }
    }
    return layers - 1;
}

std::pair<int, int> au::miditrack::gameexport::velocityLayerRange(int layer, int layers)
{
    layers = std::max(1, layers);
    layer = std::clamp(layer, 0, layers - 1);
    const int lo = 1 + (127 * layer) / layers;
    const int hi = (127 * (layer + 1)) / layers;
    return { lo, std::max(lo, hi) };
}

int au::miditrack::gameexport::curveLevel(float amount, int levels)
{
    levels = std::max(2, levels);
    return std::clamp(static_cast<int>(std::lround(std::clamp(amount, 0.0f, 1.0f) * (levels - 1))), 0, levels - 1);
}

float au::miditrack::gameexport::curveLevelAmount(int level, int levels)
{
    levels = std::max(2, levels);
    return static_cast<float>(std::clamp(level, 0, levels - 1)) / static_cast<float>(levels - 1);
}

// ---- Planning -------------------------------------------------------------------------------------

BakePlan au::miditrack::gameexport::planBake(const std::vector<BakeTrackInfo>& tracks, const std::vector<BakeNote>& notes, int maxVariants)
{
    maxVariants = std::max(1, maxVariants);
    BakePlan plan;

    bool anyCurves = false;
    for (const auto& t : tracks) {
        anyCurves = anyCurves || t.curveEffects > 0;
    }

    auto assign = [&](int levels) {
        plan.variants.clear();
        plan.noteVariant.assign(notes.size(), -1);
        plan.curveLevels = levels;
        std::map<std::pair<std::string, std::vector<int> >, size_t> index;
        for (size_t i = 0; i < notes.size(); ++i) {
            const BakeNote& note = notes[i];
            if (note.track >= tracks.size()) {
                continue;
            }
            const BakeTrackInfo& t = tracks[note.track];
            std::vector<int> lv(t.curveEffects, 0);
            bool anyOn = false;
            for (size_t k = 0; k < t.curveEffects; ++k) {
                lv[k] = curveLevel(k < note.curveAmounts.size() ? note.curveAmounts[k] : 0.0f, levels);
                anyOn = anyOn || lv[k] > 0;
            }
            if (!t.hasStaticEffects && !anyOn) {
                continue; // nothing to bake: the dry instrument plays it
            }
            const auto key = std::make_pair(t.groupKey, lv);
            auto it = index.find(key);
            if (it == index.end()) {
                it = index.emplace(key, plan.variants.size()).first;
                plan.variants.push_back({ t.groupKey, note.track, lv, 0 });
            }
            ++plan.variants[it->second].noteCount;
            plan.noteVariant[i] = static_cast<int>(it->second);
        }
    };

    assign(3);
    if (static_cast<int>(plan.variants.size()) > maxVariants && anyCurves) {
        assign(2);
        plan.warnings.push_back("Effect curves were simplified to on/off (a note gets the effect where its curve is above 50 %) "
                                "to fit \"Max baked instruments\".");
    }
    if (static_cast<int>(plan.variants.size()) <= maxVariants) {
        return plan;
    }

    // Keep the most used variants
    std::vector<size_t> order(plan.variants.size());
    for (size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return plan.variants[a].noteCount > plan.variants[b].noteCount;
    });
    std::vector<bool> keep(plan.variants.size(), false);
    for (int i = 0; i < maxVariants; ++i) {
        keep[order[static_cast<size_t>(i)]] = true;
    }

    // Each dropped variant: the nearest kept one of the same group, or the dry instrument
    std::vector<int> remap(plan.variants.size(), -1);
    for (size_t d = 0; d < plan.variants.size(); ++d) {
        if (keep[d]) {
            remap[d] = static_cast<int>(d);
            continue;
        }
        const BakeVariantPlan& dropped = plan.variants[d];
        const BakeTrackInfo& t = tracks[dropped.firstTrack];
        int best = -1;
        int bestDistance = std::numeric_limits<int>::max();
        for (size_t k = 0; k < plan.variants.size(); ++k) {
            if (!keep[k] || plan.variants[k].groupKey != dropped.groupKey) {
                continue;
            }
            int distance = 0;
            for (size_t c = 0; c < dropped.levels.size() && c < plan.variants[k].levels.size(); ++c) {
                distance += std::abs(dropped.levels[c] - plan.variants[k].levels[c]);
            }
            if (distance < bestDistance) {
                bestDistance = distance;
                best = static_cast<int>(k);
            }
        }
        if (!t.hasStaticEffects) {
            int dryDistance = 0;
            for (int l : dropped.levels) {
                dryDistance += l;
            }
            if (best < 0 || dryDistance < bestDistance) {
                best = -1;
            }
        }
        remap[d] = best;
    }

    // Warnings: per track, how many notes lost their own baked version
    std::map<std::pair<size_t, bool>, size_t> lost; // (track, dry) -> notes
    for (size_t i = 0; i < notes.size(); ++i) {
        const int v = plan.noteVariant[i];
        if (v < 0 || keep[static_cast<size_t>(v)]) {
            continue;
        }
        ++lost[{ notes[i].track, remap[static_cast<size_t>(v)] < 0 }];
    }
    for (const auto& [key, count] : lost) {
        plan.warnings.push_back("\"Max baked instruments\" reached: " + std::to_string(count) + " note" + (count == 1 ? "" : "s")
                                + " of track \"" + tracks[key.first].name + "\" play "
                                + (key.second ? "without its effects." : "with the nearest baked version of its effects."));
    }

    // Renumber
    std::vector<int> newIndex(plan.variants.size(), -1);
    std::vector<BakeVariantPlan> kept;
    for (size_t i = 0; i < plan.variants.size(); ++i) {
        if (keep[i]) {
            newIndex[i] = static_cast<int>(kept.size());
            kept.push_back(plan.variants[i]);
            kept.back().noteCount = 0;
        }
    }
    for (int& v : plan.noteVariant) {
        if (v < 0) {
            continue;
        }
        const int target = remap[static_cast<size_t>(v)];
        v = target < 0 ? -1 : newIndex[static_cast<size_t>(target)];
        if (v >= 0) {
            ++kept[static_cast<size_t>(v)].noteCount;
        }
    }
    plan.variants = std::move(kept);
    return plan;
}

// ---- Calibration -----------------------------------------------------------------------------------

BakeCalibrator::BakeCalibrator(double rate)
    : m_rate(rate)
{
}

BakeCalibrator::~BakeCalibrator()
{
    m_renderer.reset();
    if (!m_path.empty()) {
        std::error_code ec;
        fs::remove(fs::u8path(m_path), ec);
    }
}

bool BakeCalibrator::ok()
{
    if (!m_prepared) {
        m_prepared = true;
        m_ok = prepare();
    }
    return m_ok;
}

bool BakeCalibrator::prepare()
{
    const size_t frames = static_cast<size_t>(CALIBRATION_SECONDS * m_rate);
    std::vector<float> tone(frames);
    const double hz = 440.0;
    for (size_t i = 0; i < frames; ++i) {
        tone[i] = static_cast<float>(CALIBRATION_AMPLITUDE * std::sin(2.0 * PI * hz * static_cast<double>(i) / m_rate));
    }
    const std::vector<float> silence(frames, 0.0f);

    sf2::Sf2Writer w(m_rate);
    w.setInfo("ISFT", "Audacity (daw fork) game music export");
    w.setInfo("ICMT", "Calibration");
    auto gens = [](bool stereo, int side) {
        std::vector<sf2::Gen> g {
            { sf2::GEN_VEL_RANGE, sf2::range(0, 127) },
            { sf2::GEN_RELEASE_VOL_ENV, static_cast<uint16_t>(LONG_RELEASE) },
        };
        if (stereo) {
            g.push_back({ sf2::GEN_PAN, sf2::signedAmount(side == 0 ? -500 : 500) });
        }
        return g;
    };
    // Preset 0: a centred mono sample
    w.beginPreset("mono", 0, 0);
    w.setInstrumentModulators(sf2::noVelocityFilterModulators());
    const uint16_t mono = w.addSample("tone", tone, 0, frames, CALIBRATION_KEY, 0, 0);
    w.addZone(0, 127, gens(false, 0), mono);
    // Presets 1 and 2: a hard-panned stereo pair with the tone on the left / right
    for (int side = 0; side < 2; ++side) {
        w.beginPreset(side == 0 ? "left" : "right", 0, 1 + side);
        w.setInstrumentModulators(sf2::noVelocityFilterModulators());
        const uint16_t l = w.addSample("L", side == 0 ? tone : silence, 0, frames, CALIBRATION_KEY, 0, 0);
        const uint16_t r = w.addSample("R", side == 1 ? tone : silence, 0, frames, CALIBRATION_KEY, 0, 0);
        w.link(l, r);
        w.addZone(0, 127, gens(true, 0), l);
        w.addZone(0, 127, gens(true, 1), r);
    }
    const std::vector<uint8_t> bytes = w.build("Bake calibration");

    static std::atomic<int> counter { 0 };
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path path = fs::temp_directory_path()
                          / ("daw-bake-calibration-" + std::to_string(stamp) + "-" + std::to_string(counter++) + ".sf2");
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            return false;
        }
    }
    const auto u8 = path.u8string();
    m_path.assign(u8.begin(), u8.end());
    m_renderer = notetracksynth::OfflineNoteRenderer::Create(m_path, m_rate);
    return static_cast<bool>(m_renderer);
}

std::vector<float> BakeCalibrator::renderTone(int preset, int velocity, double holdSeconds, double totalSeconds, int side)
{
    const size_t hold = static_cast<size_t>(holdSeconds * m_rate);
    const size_t total = std::max(hold, static_cast<size_t>(totalSeconds * m_rate));
    std::vector<float> l(total), r(total);
    m_renderer->Silence();
    m_renderer->SetInstrument(0, preset);
    m_renderer->ControlChange(CC_REVERB_SEND, 0);
    m_renderer->ControlChange(CC_CHORUS_SEND, 0);
    m_renderer->NoteOn(CALIBRATION_KEY, velocity);
    m_renderer->Render(hold, l.data(), r.data());
    m_renderer->NoteOff(CALIBRATION_KEY);
    m_renderer->Render(total - hold, l.data() + hold, r.data() + hold);
    return side == 0 ? l : r;
}

double BakeCalibrator::gain(bool stereo, int side, int velocity)
{
    if (!ok()) {
        return 1.0;
    }
    velocity = std::clamp(velocity, 1, 127);
    side = std::clamp(side, 0, 1);
    const auto key = std::make_tuple(stereo, side, velocity);
    if (auto it = m_gains.find(key); it != m_gains.end()) {
        return it->second;
    }
    const int preset = stereo ? 1 + side : 0;
    const auto out = renderTone(preset, velocity, 0.4, 0.4, side);
    const double measured = rms(out, static_cast<size_t>(0.1 * m_rate), static_cast<size_t>(0.35 * m_rate))
                            / (CALIBRATION_AMPLITUDE / std::sqrt(2.0));
    const double g = std::max(measured, 1e-6);
    m_gains[key] = g;
    return g;
}

double BakeCalibrator::releaseDbPerSecond()
{
    if (m_release >= 0.0) {
        return m_release;
    }
    m_release = 0.0;
    if (!ok()) {
        return m_release;
    }
    const auto out = renderTone(0, 127, 0.3, 1.5, 0);
    const double a = rms(out, static_cast<size_t>(0.45 * m_rate), static_cast<size_t>(0.55 * m_rate));
    const double b = rms(out, static_cast<size_t>(1.15 * m_rate), static_cast<size_t>(1.25 * m_rate));
    if (a > 1e-9 && b > 1e-9) {
        m_release = std::clamp(20.0 * std::log10(a / b) / 0.7, 0.0, 60.0);
    }
    return m_release;
}

// ---- Rendering --------------------------------------------------------------------------------------

namespace {
struct RenderedShape {
    BakeShape shape;
    bool stereo = false;
    std::vector<float> left;   //!< or mono
    std::vector<float> right;
};
}

BakeGroupResult au::miditrack::gameexport::renderBakeGroup(const BakeGroupInput& input, const std::vector<BakeVariantRequest>& requests,
                                                           BakeCalibrator& calibrator, const std::function<bool()>& step)
{
    BakeGroupResult result;
    const double rate = calibrator.rate();
    const auto& holds = input.detail.holdSeconds;
    const int layers = std::max(1, input.detail.velocityLayers);
    if (holds.empty()) {
        result.error = "No note lengths to bake.";
        return result;
    }
    auto renderer = notetracksynth::OfflineNoteRenderer::Create(input.soundFontPath, rate);
    if (!renderer) {
        result.error = "Can't load the SoundFont " + input.soundFontPath + " to bake effects.";
        return result;
    }
    if (!calibrator.ok()) {
        result.error = "Can't measure the synth to bake effects.";
        return result;
    }
    const double releaseDb = calibrator.releaseDbPerSecond();

    std::vector<std::vector<RenderedShape> > rendered(requests.size());
    std::vector<int> stageCounts(requests.size(), 0);
    float peak = 0.0f;
    std::vector<float> blockL(BLOCK), blockR(BLOCK), inter(2 * BLOCK);

    for (size_t ri = 0; ri < requests.size(); ++ri) {
        const BakeVariantRequest& req = requests[ri];
        for (const BakeShape& shape : req.shapes) {
            if (step && !step()) {
                result.cancelled = true;
                result.error = "Cancelled.";
                return result;
            }
            const double hold = holds[std::min(shape.bucket, holds.size() - 1)];
            const size_t holdFrames = std::max<size_t>(1, static_cast<size_t>(std::lround(hold * rate)));
            const size_t maxFrames = holdFrames + static_cast<size_t>(std::lround(std::max(0.5, input.tailSeconds) * rate));
            int velocity = 0;
            if (auto it = req.layerVelocity.find(shape.layer); it != req.layerVelocity.end()) {
                velocity = it->second;
            }
            if (velocity <= 0) {
                const auto [lo, hi] = velocityLayerRange(shape.layer, layers);
                velocity = (lo + hi + 1) / 2;
            }

            renderer->Silence();
            renderer->SetInstrument(input.bank, input.program);
            auto chain = notetracksynth::LiveEffectChain::BuildOffline(input.states, req.amounts, rate, BLOCK);
            stageCounts[ri] = std::max(stageCounts[ri], chain ? static_cast<int>(chain->StageCount()) : 0);

            RenderedShape out;
            out.shape = shape;
            out.left.reserve(maxFrames);
            out.right.reserve(maxFrames);
            renderer->NoteOn(shape.pitch, velocity);
            bool released = false;
            float runPeak = 0.0f;
            size_t quiet = 0;
            for (size_t pos = 0; pos < maxFrames;) {
                if (!released && pos >= holdFrames) {
                    renderer->NoteOff(shape.pitch);
                    released = true;
                }
                size_t n = std::min(BLOCK, maxFrames - pos);
                if (!released) {
                    n = std::min(n, holdFrames - pos);
                }
                renderer->Render(n, blockL.data(), blockR.data());
                for (size_t i = 0; i < n; ++i) {
                    inter[2 * i] = blockL[i];
                    inter[2 * i + 1] = blockR[i];
                }
                if (chain) {
                    chain->Process(inter.data(), n);
                }
                float blockPeak = 0.0f;
                for (size_t i = 0; i < n; ++i) {
                    out.left.push_back(inter[2 * i]);
                    out.right.push_back(inter[2 * i + 1]);
                    blockPeak = std::max({ blockPeak, std::abs(inter[2 * i]), std::abs(inter[2 * i + 1]) });
                }
                runPeak = std::max(runPeak, blockPeak);
                pos += n;
                if (released) {
                    const float floor = std::max(1e-6f, runPeak * TAIL_FLOOR);
                    quiet = blockPeak < floor ? quiet + n : 0;
                    if (quiet >= static_cast<size_t>(QUIET_STOP_SECONDS * rate)) {
                        break;
                    }
                }
            }

            // Trim the silent end, with a short fade so it doesn't click
            const float floor = std::max(1e-6f, runPeak * TAIL_FLOOR);
            size_t end = 0;
            for (size_t i = out.left.size(); i-- > 0;) {
                if (std::abs(out.left[i]) >= floor || std::abs(out.right[i]) >= floor) {
                    end = i + 1;
                    break;
                }
            }
            end = std::max<size_t>(std::min(out.left.size(), end + static_cast<size_t>(0.02 * rate)), std::min<size_t>(64, out.left.size()));
            out.left.resize(end);
            out.right.resize(end);
            const size_t fade = std::min(end / 4, static_cast<size_t>(0.01 * rate));
            for (size_t i = 0; i < fade; ++i) {
                const float g = static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, fade));
                out.left[end - 1 - i] *= g;
                out.right[end - 1 - i] *= g;
            }

            // The player's release fades the sample from the note-off on: make up for it
            if (releaseDb > 0.0) {
                for (size_t i = holdFrames; i < end; ++i) {
                    const double t = static_cast<double>(i - holdFrames) / rate;
                    const float g = static_cast<float>(std::pow(10.0, std::min(releaseDb * t, MAX_RELEASE_BOOST_DB) / 20.0));
                    out.left[i] *= g;
                    out.right[i] *= g;
                }
            }

            // Mono when both sides are the same; levels so the player gives back what was rendered
            float diff = 0.0f;
            float level = 0.0f;
            for (size_t i = 0; i < end; ++i) {
                diff = std::max(diff, std::abs(out.left[i] - out.right[i]));
                level = std::max({ level, std::abs(out.left[i]), std::abs(out.right[i]) });
            }
            out.stereo = diff > level * 0.001f;
            if (out.stereo) {
                const float gl = static_cast<float>(1.0 / calibrator.gain(true, 0, velocity));
                const float gr = static_cast<float>(1.0 / calibrator.gain(true, 1, velocity));
                for (size_t i = 0; i < end; ++i) {
                    out.left[i] *= gl;
                    out.right[i] *= gr;
                    peak = std::max({ peak, std::abs(out.left[i]), std::abs(out.right[i]) });
                }
            } else {
                const float g = static_cast<float>(0.5 / calibrator.gain(false, 0, velocity));
                for (size_t i = 0; i < end; ++i) {
                    out.left[i] = (out.left[i] + out.right[i]) * g;
                    peak = std::max(peak, std::abs(out.left[i]));
                }
                out.right.clear();
                out.right.shrink_to_fit();
            }
            rendered[ri].push_back(std::move(out));
        }
    }

    result.gainScale = peak > PEAK_LIMIT ? PEAK_LIMIT / peak : 1.0;
    const float scale = static_cast<float>(result.gainScale);

    // One SoundFont per variant: a preset per used length bucket
    for (size_t ri = 0; ri < requests.size(); ++ri) {
        const BakeVariantRequest& req = requests[ri];
        BakedVariant variant;
        variant.effectStages = stageCounts[ri];
        sf2::Sf2Writer w(rate);
        w.setInfo("ISFT", "Audacity (daw fork) game music export");
        w.setInfo("ICMT", "Baked effects for " + input.instrumentName);

        std::set<size_t> buckets;
        for (const auto& r : rendered[ri]) {
            buckets.insert(r.shape.bucket);
        }
        int program = 0;
        for (size_t bucket : buckets) {
            w.beginPreset(req.presetName + " " + holdText(holds[std::min(bucket, holds.size() - 1)]), 0, program++);
            w.setInstrumentModulators(sf2::noVelocityFilterModulators());
            variant.presetBuckets.push_back(bucket);

            struct Entry {
                int pitch;
                int layer;
                std::vector<uint16_t> ids;
            };
            std::vector<Entry> entries;
            for (auto& r : rendered[ri]) {
                if (r.shape.bucket != bucket) {
                    continue;
                }
                const std::string base = std::to_string(r.shape.pitch) + "v" + std::to_string(r.shape.layer) + "b" + std::to_string(bucket);
                Entry e { r.shape.pitch, r.shape.layer, {} };
                auto add = [&](std::vector<float>& pcm, const std::string& name) {
                    for (float& x : pcm) {
                        x *= scale;
                    }
                    e.ids.push_back(w.addSample(name, pcm, 0, pcm.size(), static_cast<uint8_t>(std::clamp(r.shape.pitch, 0, 127)), 0, 0));
                    variant.bytes += pcm.size() * 2;
                    ++variant.samples;
                };
                add(r.left, r.stereo ? base + "L" : base);
                if (r.stereo) {
                    add(r.right, base + "R");
                    w.link(e.ids[0], e.ids[1]);
                }
                variant.seconds += static_cast<double>(r.left.size()) / rate;
                variant.shapeSeconds[r.shape] = static_cast<double>(r.left.size()) / rate;
                r.left = {};
                r.right = {};
                entries.push_back(std::move(e));
            }
            if (entries.empty()) {
                continue;
            }

            // Every key and velocity plays the nearest baked note (pitched from it), so a game that
            // transposes the MIDI still makes sound
            struct Run {
                int lo;
                int hi;
                size_t entry;
                bool operator==(const Run& o) const { return lo == o.lo && hi == o.hi && entry == o.entry; }
            };
            auto runsFor = [&](int layer) {
                auto nearest = [&](int key) {
                    size_t best = 0;
                    int bestCost = std::numeric_limits<int>::max();
                    for (size_t j = 0; j < entries.size(); ++j) {
                        const int cost = 8 * std::abs(key - entries[j].pitch) + 48 * std::abs(layer - entries[j].layer)
                                         + (entries[j].pitch < key ? 1 : 0); // ties: the note above
                        if (cost < bestCost) {
                            bestCost = cost;
                            best = j;
                        }
                    }
                    return best;
                };
                std::vector<Run> runs;
                for (int key = 0; key <= 127; ++key) {
                    const size_t e = nearest(key);
                    if (!runs.empty() && runs.back().entry == e) {
                        runs.back().hi = key;
                    } else {
                        runs.push_back({ key, key, e });
                    }
                }
                return runs;
            };
            // Neighbouring layers that play the same notes share their zones
            std::vector<std::pair<std::pair<int, int>, std::vector<Run> > > groups;
            for (int layer = 0; layer < layers; ++layer) {
                auto [vlo, vhi] = velocityLayerRange(layer, layers);
                if (layer == 0) {
                    vlo = 0;
                }
                auto runs = runsFor(layer);
                if (!groups.empty() && groups.back().second == runs) {
                    groups.back().first.second = vhi;
                } else {
                    groups.push_back({ { vlo, vhi }, std::move(runs) });
                }
            }
            for (const auto& [velocities, runs] : groups) {
                for (const Run& run : runs) {
                    const Entry& entry = entries[run.entry];
                    for (size_t c = 0; c < entry.ids.size(); ++c) {
                        std::vector<sf2::Gen> gens {
                            { sf2::GEN_VEL_RANGE, sf2::range(velocities.first, velocities.second) },
                            { sf2::GEN_RELEASE_VOL_ENV, static_cast<uint16_t>(LONG_RELEASE) },
                        };
                        if (entry.ids.size() == 2) {
                            gens.push_back({ sf2::GEN_PAN, sf2::signedAmount(c == 0 ? -500 : 500) });
                        }
                        w.addZone(run.lo, run.hi, gens, entry.ids[c]);
                    }
                }
            }
        }
        rendered[ri].clear();

        std::string error;
        variant.font = SoundFontFile::parse(w.build(req.presetName), &error);
        if (!variant.font) {
            result.error = "Can't build the baked instrument \"" + req.presetName + "\": " + error;
            return result;
        }
        result.variants.push_back(std::move(variant));
    }
    result.ok = true;
    return result;
}
