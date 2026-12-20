/*
* Audacity: A Digital Audio Editor
*
* daw/main: the steps and thresholds come from the prototype measured in .ai/notes/song-to-midi.md
*/
#include "transcriber.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

#include "beatfinder.h"
#include "dsp.h"

namespace au::songtomidi {
namespace {
constexpr int KEYS = PitchActivations::KEYS;
constexpr int LOWEST = PitchActivations::LOWEST_KEY;
constexpr double FRAME = static_cast<double>(PitchModel::HOP) / PitchModel::RATE;
constexpr int STEPS_PER_BAR = 16;

//! Where the sixteenth notes are
struct Grid {
    double step = 0.0;   //!< seconds
    double offset = 0.0; //!< seconds to step 0
    int beatStep = 0;    //!< steps 0..3: the first one on a beat
    bool isSet() const { return step > 0.0; }
};

struct PartRules {
    double attack = 0.0;       //!< how sure a note start must be
    double sustain = 0.0;      //!< how sure a note must be to go on
    float repeatRise = 0.0f;   //!< dB a key that is already sounding must jump to count as struck again
    double dip = 0.0;          //!< ... and how far it must have faded before that; 0 = not checked
    bool single = true;        //!< one note at a time
    int shortest = 5;          //!< frames
    int lowKey = 21;
    int highKey = 108;
    bool pullLate = false;     //!< slow attacks are heard a sixteenth late
    double foldLikeness = 0.0; //!< average bars at least this alike; 0 = don't
    double soft = 0.0;         //!< also take notes without an attack that get this sure; 0 = don't
};

PartRules rulesFor(Part part)
{
    switch (part) {
    case Part::Bass: return { 0.3, 0.2, 4.0f, 0.0, true, 4, 21, 67, false, 0.7, 0.0 };
    case Part::Chords: return { 0.55, 0.3, 10.0f, 0.3, false, 5, 28, 103, true, 0.0, 0.45 };
    default: break;
    }
    return { 0.6, 0.35, 10.0f, 0.0, true, 5, 36, 108, true, 0.0, 0.0 };
}

struct Event {
    int first = 0;  //!< frames
    int last = 0;
    int key = 0;    //!< MIDI
    float strength = 0.0f;
};

//! How many dB each key rises at each frame, the median over its harmonics: a new attack lifts them all,
//! while other notes starting lift only those they share
std::vector<float> attackRises(const std::vector<float>& audio, size_t frames, int threads)
{
    constexpr size_t FFT_SIZE = 8192;
    constexpr int HARMONICS = 6;
    constexpr size_t ROW = KEYS * HARMONICS;
    std::vector<int> bins(ROW, -1);
    for (int key = 0; key < KEYS; ++key) {
        const double pitch = 440.0 * std::pow(2.0, (key + LOWEST - 69) / 12.0);
        for (int h = 0; h < HARMONICS; ++h) {
            if ((h > 0 || pitch > 60.0) && pitch * (h + 1) < 9000.0) {
                bins[key * HARMONICS + h] = static_cast<int>(std::lround(pitch * (h + 1) / (PitchModel::RATE / FFT_SIZE)));
            }
        }
    }
    std::vector<float> levels(frames * ROW, 0.0f);
    std::vector<float> tops(frames, 0.0f);
    dsp::powerFrames(audio, 2048, FFT_SIZE, PitchModel::HOP, threads, [&](size_t frame, const float* power) {
        if (frame >= frames) {
            return;
        }
        tops[frame] = *std::max_element(power, power + FFT_SIZE / 2 + 1);
        for (size_t i = 0; i < ROW; ++i) {
            if (bins[i] >= 0) {
                levels[frame * ROW + i] = *std::max_element(power + std::max(0, bins[i] - 2), power + bins[i] + 3);
            }
        }
    });
    const float floor = std::max(1e-12f, *std::max_element(tops.begin(), tops.end()) * 1e-6f);
    for (float& v : levels) {
        v = 10.0f * std::log10(v + floor);
    }
    constexpr size_t EDGE = 9;
    std::vector<float> rises(frames * KEYS, 30.0f);
    std::vector<float> perHarmonic;
    for (size_t t = EDGE; t < frames; ++t) {
        for (int key = 0; key < KEYS; ++key) {
            perHarmonic.clear();
            for (int h = 0; h < HARMONICS; ++h) {
                const size_t i = static_cast<size_t>(key * HARMONICS + h);
                if (bins[i] < 0) {
                    continue;
                }
                float after = levels[t * ROW + i];
                for (size_t k = 1; k < 5 && t + k < frames; ++k) {
                    after = std::max(after, levels[(t + k) * ROW + i]);
                }
                float before = levels[(t - 3) * ROW + i];
                for (size_t k = 4; k < EDGE; ++k) {
                    before = std::min(before, levels[(t - k) * ROW + i]);
                }
                perHarmonic.push_back(after - before);
            }
            rises[t * KEYS + key] = static_cast<float>(std::min(30.0, dsp::median(perHarmonic)));
        }
    }
    return rises;
}

//! For each bar, the bars most like it (itself included), best first
std::vector<std::vector<size_t> > alikeBars(const std::vector<std::vector<float> >& bars, double likeness)
{
    constexpr size_t MOST = 8;
    std::vector<std::vector<float> > unit = bars;
    for (std::vector<float>& bar : unit) {
        double sum = 0.0;
        for (const float v : bar) {
            sum += static_cast<double>(v) * v;
        }
        const float scale = static_cast<float>(1.0 / (std::sqrt(sum) + 1e-6));
        for (float& v : bar) {
            v *= scale;
        }
    }
    std::vector<std::vector<size_t> > result(bars.size());
    for (size_t a = 0; a < bars.size(); ++a) {
        std::vector<std::pair<double, size_t> > found;
        for (size_t b = 0; b < bars.size(); ++b) {
            const double like = std::inner_product(unit[a].begin(), unit[a].end(), unit[b].begin(), 0.0);
            if (like > likeness) {
                found.push_back({ -like, b });
            }
        }
        std::sort(found.begin(), found.end());
        for (size_t i = 0; i < std::min(MOST, found.size()); ++i) {
            result[a].push_back(found[i].second);
        }
    }
    return result;
}

//! Music repeats and mistakes don't: average the values of bars that are alike
void foldBars(const std::vector<std::vector<float>*>& values, size_t frames, const Grid& grid, double likeness)
{
    constexpr size_t PER_STEP = 24;
    constexpr size_t PER_BAR = STEPS_PER_BAR * PER_STEP;
    const double length = static_cast<double>(frames) * FRAME - grid.offset;
    const size_t bars = length > 0.0 ? static_cast<size_t>(length / grid.step) / STEPS_PER_BAR : 0;
    if (bars < 3) {
        return;
    }
    const auto frameAt = [&](size_t bar, size_t slot) {
        const double time = grid.offset + static_cast<double>(bar * PER_BAR + slot) * grid.step / PER_STEP;
        return static_cast<size_t>(std::clamp<long long>(std::llround(time / FRAME), 0, static_cast<long long>(frames) - 1));
    };
    const size_t kinds = values.size();
    std::vector<std::vector<float> > shapes(bars, std::vector<float>(STEPS_PER_BAR * KEYS * kinds, 0.0f));
    for (size_t bar = 0; bar < bars; ++bar) {
        for (size_t slot = 0; slot < PER_BAR; ++slot) {
            const size_t frame = frameAt(bar, slot);
            for (size_t k = 0; k < kinds; ++k) {
                const float scale = (k == 2 ? 1.0f / 30.0f : 1.0f) / PER_STEP; // rises are in dB, up to 30
                for (int key = 0; key < KEYS; ++key) {
                    shapes[bar][((slot / PER_STEP) * kinds + k) * KEYS + key] += (*values[k])[frame * KEYS + key] * scale;
                }
            }
        }
    }
    const auto alike = alikeBars(shapes, likeness);
    for (std::vector<float>* value : values) {
        const std::vector<float> from = *value;
        for (size_t frame = 0; frame < frames; ++frame) {
            const long long slot = std::llround((static_cast<double>(frame) * FRAME - grid.offset) / grid.step * PER_STEP);
            if (slot < 0 || slot >= static_cast<long long>(bars * PER_BAR)) {
                continue;
            }
            const std::vector<size_t>& group = alike[static_cast<size_t>(slot) / PER_BAR];
            if (group.size() < 2) {
                continue;
            }
            float* to = value->data() + frame * KEYS;
            std::fill_n(to, KEYS, 0.0f);
            for (const size_t bar : group) {
                const float* row = from.data() + frameAt(bar, static_cast<size_t>(slot) % PER_BAR) * KEYS;
                for (int key = 0; key < KEYS; ++key) {
                    to[key] += row[key] / static_cast<float>(group.size());
                }
            }
        }
    }
}

std::vector<Event> findNotes(PitchActivations& a, const std::vector<float>& rises, const PartRules& rules)
{
    const int frames = static_cast<int>(a.frames);
    const int low = rules.lowKey - LOWEST;
    const int high = rules.highKey - LOWEST;
    constexpr int SOON = 12; // 0.14 s: longer merges real sixteenth notes
    constexpr float SOON_RISE = 6.0f;
    constexpr int RIPPLE = 10;            // frames in which one attack can peak twice
    constexpr float RIPPLE_HEIGHT = 1.2f; // ... unless the second peak stands out this much
    constexpr float CLEAR_ATTACK = 0.7f;  // struck again for sure, however little the note had faded
    constexpr float CLEAR_RISE = 16.0f;
    constexpr int SOFT_SHORTEST = 22; // 0.25 s
    if (rules.single) {
        // Keep the strongest key of each frame and its neighbours
        for (int t = 0; t < frames; ++t) {
            float* row = a.sounding.data() + t * KEYS;
            const int top = static_cast<int>(std::max_element(row + low, row + high + 1) - row);
            for (int key = 0; key < KEYS; ++key) {
                if (std::abs(key - top) > 1) {
                    row[key] = 0.0f;
                    a.starting[t * KEYS + key] = 0.0f;
                }
            }
        }
    }
    const auto sounding = [&](int t, int key) { return a.sounding[t * KEYS + key]; };
    const auto starting = [&](int t, int key) { return t < 0 || t >= frames ? 0.0f : a.starting[t * KEYS + key]; };

    std::vector<Event> events;
    for (int key = low; key <= high; ++key) {
        const size_t eventsBefore = events.size();
        std::vector<int> starts;
        int lastPeak = -100;
        for (int t = 0; t < frames; ++t) {
            const float s = starting(t, key);
            if (s <= rules.attack || s < starting(t - 1, key) || s < starting(t + 1, key)) {
                continue;
            }
            const bool close = t - lastPeak <= 3;
            lastPeak = t;
            if (close) {
                continue;
            }
            bool held = t > 6;
            for (int i = std::max(0, t - 6); held && i < t - 1; ++i) {
                held = sounding(i, key) >= rules.sustain;
            }
            if (held && !starts.empty() && t - starts.back() < RIPPLE) {
                float between = 1.0f;
                for (int i = starts.back(); i < t; ++i) {
                    between = std::min(between, starting(i, key));
                }
                if (s < RIPPLE_HEIGHT * between) {
                    continue;
                }
            }
            const bool clear = s > CLEAR_ATTACK && rises[t * KEYS + key] >= CLEAR_RISE;
            if (held && rules.dip > 0.0 && !clear) {
                float lowest = 1.0f;
                float highest = 0.0f;
                for (int i = std::max(0, t - 7); i <= t; ++i) {
                    lowest = std::min(lowest, sounding(i, key));
                }
                for (int i = t; i < std::min(frames, t + 10); ++i) {
                    highest = std::max(highest, sounding(i, key));
                }
                if (lowest > rules.dip * highest) {
                    continue;
                }
            }
            // Attacks take a while: a second peak soon after a note began is most likely the same note
            const bool soon = held && !starts.empty() && t - starts.back() < SOON;
            if (rises[t * KEYS + key] >= (held ? (soon ? std::max(SOON_RISE, rules.repeatRise) : rules.repeatRise) : 0.0f)) {
                starts.push_back(t);
            }
        }
        for (size_t i = 0; i < starts.size(); ++i) {
            const int first = starts[i];
            const int limit = i + 1 < starts.size() ? starts[i + 1] : frames;
            int end = first + 1;
            int missing = 0;
            for (; end < limit && missing < 8; ++end) {
                missing = sounding(end, key) < rules.sustain ? missing + 1 : 0;
            }
            end -= missing;
            if (end - first < rules.shortest) {
                continue;
            }
            float sum = 0.0f;
            for (int t = first; t < end; ++t) {
                sum += sounding(t, key);
            }
            events.push_back({ first, end, key + LOWEST, sum / static_cast<float>(end - first) });
        }
        if (rules.soft <= 0.0) {
            continue;
        }
        // Notes that fade in, like pads, have no attack to find: whatever else sounds steadily for a while
        std::vector<bool> taken(static_cast<size_t>(frames), false);
        for (size_t i = eventsBefore; i < events.size(); ++i) {
            for (int t = std::max(0, events[i].first - SOFT_SHORTEST / 2); t < std::min(frames, events[i].last + SOFT_SHORTEST / 2); ++t) {
                taken[t] = true;
            }
        }
        for (int t = 0; t < frames; ++t) {
            const int first = t;
            float sum = 0.0f;
            float top = 0.0f;
            for (int missing = 0; t < frames && !taken[t] && missing < 4; ++t) {
                missing = sounding(t, key) < rules.sustain ? missing + 1 : 0;
                if (missing && sum == 0.0f) {
                    break;
                }
                sum += sounding(t, key);
                top = std::max(top, sounding(t, key));
            }
            if (t - first >= SOFT_SHORTEST && top >= rules.soft) {
                events.push_back({ first, t, key + LOWEST, sum / static_cast<float>(t - first) });
            }
        }
    }
    return events;
}

struct PlacedNote {
    HeardNote note;
    float strength = 0.0f;
};

std::vector<PlacedNote> place(const std::vector<Event>& events, const Grid& grid, bool pullLate)
{
    std::vector<PlacedNote> placed;
    if (!grid.isSet()) {
        for (const Event& e : events) {
            placed.push_back({ { e.first * FRAME, (e.last - e.first) * FRAME, e.key, 100 }, e.strength });
        }
        return placed;
    }
    struct Cell {
        double length;
        float strength;
    };
    std::map<std::pair<int, int>, Cell> cells; // (step, key)
    for (const Event& e : events) {
        int step = static_cast<int>(std::lround((e.first * FRAME - grid.offset) / grid.step));
        double length = std::max(1.0, std::round((e.last - e.first) * FRAME / grid.step * 2.0) / 2.0);
        if (pullLate && length >= 6.0 && step > 0 && ((step - 1 - grid.beatStep) % 4 + 4) % 4 == 0) {
            --step;
            length += 1.0;
        }
        if (step < 0) {
            continue;
        }
        const auto [it, added] = cells.insert({ { step, e.key }, { length, e.strength } });
        if (!added && it->second.strength < e.strength) {
            it->second = { length, e.strength };
        }
    }
    for (const auto& [at, cell] : cells) {
        placed.push_back({ { std::max(0.0, grid.offset + at.first * grid.step), cell.length * grid.step, at.second, 100 }, cell.strength });
    }
    return placed;
}

//! Loudness of the audio at each note's start: sets the velocities and drops notes heard in near-silence
//! (the model scales each two seconds to full range, so it also hears noise)
void weighNotes(std::vector<PlacedNote>& notes, const std::vector<float>& audio)
{
    constexpr double LENGTH = 0.12;
    constexpr double QUIETEST = -40.0;
    if (notes.empty()) {
        return;
    }
    std::vector<float> levels;
    for (const PlacedNote& n : notes) {
        const size_t first = std::min(audio.size(), static_cast<size_t>(n.note.start * PitchModel::RATE));
        const size_t last = std::min(audio.size(), first + static_cast<size_t>(std::min(LENGTH, n.note.duration) * PitchModel::RATE));
        double sum = 0.0;
        for (size_t i = first; i < last; ++i) {
            sum += static_cast<double>(audio[i]) * audio[i];
        }
        levels.push_back(static_cast<float>(10.0 * std::log10(sum / static_cast<double>(std::max<size_t>(1, last - first)) + 1e-12)));
    }
    const double loud = dsp::percentile(levels, 90.0);
    std::vector<PlacedNote> kept;
    for (size_t i = 0; i < notes.size(); ++i) {
        const double below = levels[i] - loud;
        if (below < QUIETEST || levels[i] < -80.0f) {
            continue;
        }
        notes[i].note.velocity = std::clamp(static_cast<int>(std::lround(100.0 + 2.0 * below)), 30, 120);
        kept.push_back(notes[i]);
    }
    notes = std::move(kept);
}

//! Sorted, with no overlap within a pitch, or at all when the part plays one note at a time
std::vector<HeardNote> tidy(std::vector<PlacedNote> notes, bool single, double length)
{
    constexpr double SAME_TIME = 0.03;
    constexpr double SHORTEST = 0.03;
    std::sort(notes.begin(), notes.end(), [](const PlacedNote& a, const PlacedNote& b) {
        return a.note.start != b.note.start ? a.note.start < b.note.start : a.note.pitch < b.note.pitch;
    });
    std::vector<PlacedNote> result;
    std::map<int, size_t> last; // by pitch, or all under 0
    for (const PlacedNote& n : notes) {
        const int voice = single ? 0 : n.note.pitch;
        const auto it = last.find(voice);
        if (it != last.end()) {
            PlacedNote& before = result[it->second];
            if (n.note.start - before.note.start < SAME_TIME) {
                if (n.strength > before.strength) {
                    before = n;
                }
                continue;
            }
            before.note.duration = std::min(before.note.duration, n.note.start - before.note.start);
        }
        last[voice] = result.size();
        result.push_back(n);
    }
    std::vector<HeardNote> out;
    for (PlacedNote& n : result) {
        n.note.duration = std::min(n.note.duration, length - n.note.start);
        if (n.note.duration >= SHORTEST) {
            out.push_back(n.note);
        }
    }
    std::sort(out.begin(), out.end(), [](const HeardNote& a, const HeardNote& b) {
        return a.start != b.start ? a.start < b.start : a.pitch < b.pitch;
    });
    return out;
}

std::vector<HeardNote> findDrums(const AttackBands& bands, const Grid& steps, bool fold, bool snap, double sensitivity)
{
    constexpr int BANDS = AttackBands::COUNT;
    constexpr int FEATURES = 2 * BANDS;
    constexpr double FOLD_LIKENESS = 0.75;
    constexpr size_t PEAK_FRAMES = 6; // 30 ms
    const double hop = bands.hopSeconds;
    const double length = static_cast<double>(bands.frames) * hop;
    const size_t count = static_cast<size_t>(std::max(0.0, (length - steps.offset) / steps.step));
    if (count == 0) {
        return {};
    }
    // Every sixteenth: the biggest jump and the loudest level of each band around it
    std::vector<float> jump(count * BANDS, 0.0f);
    std::vector<float> level(count * BANDS, -100.0f);
    std::vector<float> when(count * BANDS, 0.0f);
    for (size_t s = 0; s < count; ++s) {
        const double centre = steps.offset + static_cast<double>(s) * steps.step;
        const size_t first = static_cast<size_t>(std::max(0.0, (centre - 0.4 * steps.step) / hop));
        const size_t last = std::min(bands.frames, static_cast<size_t>(std::max(0.0, (centre + 0.5 * steps.step) / hop)));
        for (int b = 0; b < BANDS; ++b) {
            for (size_t i = first; i < last; ++i) {
                if (bands.rise[b][i] > jump[s * BANDS + b]) {
                    jump[s * BANDS + b] = bands.rise[b][i];
                    when[s * BANDS + b] = static_cast<float>(static_cast<double>(i) * hop);
                }
            }
            // The level just after the jump, not the tail of the hit before
            const size_t at = static_cast<size_t>(std::lround(when[s * BANDS + b] / hop));
            for (size_t i = std::max(first, at); i < std::min(last, at + PEAK_FRAMES); ++i) {
                level[s * BANDS + b] = std::max(level[s * BANDS + b], bands.level[b][i]);
            }
        }
    }
    double loud[BANDS] = {};
    for (int b = 0; b < BANDS; ++b) {
        std::vector<float> heard;
        for (size_t s = 0; s < count; ++s) {
            if (level[s * BANDS + b] > -70.0f) {
                heard.push_back(level[s * BANDS + b]);
            }
        }
        loud[b] = heard.empty() ? 0.0 : dsp::percentile(heard, 97.0);
    }
    std::vector<float> features(count * FEATURES);
    for (size_t s = 0; s < count; ++s) {
        for (int b = 0; b < BANDS; ++b) {
            features[s * FEATURES + b] = std::clamp(jump[s * BANDS + b], 0.0f, 30.0f) / 30.0f;
            features[s * FEATURES + BANDS + b]
                = static_cast<float>(std::clamp((level[s * BANDS + b] - loud[b] + 40.0) / 40.0, 0.0, 1.3));
        }
    }
    const size_t bars = count / STEPS_PER_BAR;
    if (fold && bars > 3) {
        constexpr size_t PER_BAR = STEPS_PER_BAR * FEATURES;
        std::vector<float> mean(PER_BAR, 0.0f);
        for (size_t i = 0; i < bars * PER_BAR; ++i) {
            mean[i % PER_BAR] += features[i] / static_cast<float>(bars);
        }
        std::vector<std::vector<float> > shapes(bars);
        for (size_t i = 0; i < bars * PER_BAR; ++i) {
            shapes[i / PER_BAR].push_back(features[i] - 0.5f * mean[i % PER_BAR]);
        }
        const auto alike = alikeBars(shapes, FOLD_LIKENESS);
        const std::vector<float> from = features;
        for (size_t i = 0; i < bars * PER_BAR; ++i) {
            const std::vector<size_t>& group = alike[i / PER_BAR];
            float sum = 0.0f;
            for (const size_t bar : group) {
                sum += from[bar * PER_BAR + i % PER_BAR];
            }
            features[i] = group.empty() ? from[i] : sum / static_cast<float>(group.size());
        }
    }

    const double change = sensitivity - 0.5;
    const double needed = std::max(2.0, 6.0 - 8.0 * change); // dB of jump
    const double deeper = 16.0 * change;                     // dB further below the loudest hits
    enum Band { Low = 0, Body, Snap, Air };
    std::vector<PlacedNote> hits;
    for (size_t s = 0; s < count; ++s) {
        const float* f = features.data() + s * FEATURES;
        const auto levelOf = [&](int b) { return f[BANDS + b] * 40.0 - 40.0; };
        const auto on = [&](int b, double below) { return f[b] * 30.0 > needed && levelOf(b) > -(below + deeper); };
        const auto hit = [&](int key, int b) {
            const double placedAt = steps.offset + static_cast<double>(s) * steps.step;
            const double start = snap || jump[s * BANDS + b] <= 0.0f ? placedAt : when[s * BANDS + b];
            const int velocity = std::clamp(static_cast<int>(std::lround(112.0 + levelOf(b) * 2.2)), 35, 120);
            hits.push_back({ { std::max(0.0, start), steps.step, key, velocity }, f[b] });
        };
        // A kick clicks too: a snare together with it must be nearly as loud as the loudest ones
        const bool kick = on(Low, 8.0);
        const double snareDepth = kick ? 5.0 : 10.0;
        const bool snare = on(Body, snareDepth) && on(Snap, snareDepth);
        if (kick) {
            hit(36, Low);
        }
        if (snare) {
            hit(38, Body);
        }
        // A snare is bright too: a hi-hat on top of it must be brighter than the snare's snap
        if (on(Air, 20.0) && !(snare && levelOf(Air) < levelOf(Snap))) {
            hit(42, Air);
        }
    }
    return tidy(std::move(hits), false, length);
}
}

Transcription transcribe(const std::vector<float>& audio, double rate, const TranscribeSettings& settings, const PitchModel& model,
                         const TranscribeProgress& progress)
{
    Transcription result;
    const auto report = [&](double part) {
        if (progress && !progress(part)) {
            result.cancelled = true;
        }
        return !result.cancelled;
    };
    if (audio.empty() || rate <= 0.0 || !report(0.0)) {
        return result;
    }
    const double length = static_cast<double>(audio.size()) / rate;

    const AttackBands bands = attackBands(audio, rate, settings.threads);
    const bool given = settings.timing == Timing::AudioBeat && settings.tempo > 0.0;
    const Beat beat = findBeat(bands, given ? settings.tempo : 0.0);
    result.clearBeat = beat.tempo > 0.0 && (beat.clear || given);
    const Grid heard = result.clearBeat ? Grid { beat.step(), beat.offset, beat.beatStep } : Grid {};

    Grid grid; // not set: as played
    if (settings.timing == Timing::AudioBeat) {
        grid = heard;
        result.tempo = grid.isSet() ? beat.tempo : 0.0;
    } else if (settings.timing == Timing::ProjectBeat && settings.projectTempo > 0.0) {
        grid.step = 15.0 / settings.projectTempo;
        const double steps = std::floor(settings.projectOffset / grid.step + 1e-6);
        grid.offset = settings.projectOffset - steps * grid.step;
        grid.beatStep = ((static_cast<int>(steps) % 4) + 4) % 4;
        result.tempo = settings.projectTempo;
    }
    if (!report(0.1)) {
        return result;
    }

    if (settings.part == Part::Drums) {
        constexpr double ANY_STEP = 0.11; // no beat to go by: short enough to tell fast hits apart
        const Grid steps = grid.isSet() ? grid : heard.isSet() ? heard : Grid { ANY_STEP, 0.0, 0 };
        result.notes = findDrums(bands, steps, grid.isSet() || heard.isSet(), grid.isSet(), settings.sensitivity);
        report(1.0);
        return result;
    }

    PartRules rules = rulesFor(settings.part);
    const double easier = std::pow(2.0, (0.5 - settings.sensitivity) * 1.6);
    rules.attack = std::min(0.95, rules.attack * easier);
    rules.sustain = std::min(0.9, rules.sustain * std::sqrt(easier));

    const std::vector<float> slow = dsp::resample(audio, rate, PitchModel::RATE);
    PitchActivations activations = model.run(slow, settings.threads, [&](double part) {
        return !progress || progress(0.1 + 0.7 * part);
    });
    if (activations.frames == 0) {
        result.cancelled = model.isLoaded() && slow.size() >= PitchModel::HOP;
        return result;
    }
    std::vector<float> rises = attackRises(slow, activations.frames, settings.threads);
    if (!report(0.95)) {
        return result;
    }
    if (rules.foldLikeness > 0.0 && heard.isSet()) {
        foldBars({ &activations.sounding, &activations.starting, &rises }, activations.frames, heard, rules.foldLikeness);
    }
    std::vector<PlacedNote> notes = place(findNotes(activations, rises, rules), grid, rules.pullLate);
    weighNotes(notes, slow);
    result.notes = tidy(std::move(notes), rules.single, length);
    report(1.0);
    return result;
}
}
