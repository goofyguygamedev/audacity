/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: effect curves, see `.ai/DECISIONS.md` (ADR-0015, effect curves)
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

//! When, and how much of, a curve-driven track effect is heard: the effect curves of the track's
//! clips and MIDI boxes that drive one effect, as tables of amounts (0 = dry, 1 = fully wet) on the
//! timeline. Built in the main thread and swapped in whole, so the audio thread only reads it.
struct EffectCurveSchedule {
    struct Segment {
        double start = 0.0;        //!< timeline seconds
        double end = 0.0;
        std::vector<float> table;  //!< amounts evenly spaced from `start` to `end`, both included
    };

    std::vector<Segment> segments;

    //! The amount at timeline time `t`: 0 outside every segment; where segments overlap, the largest
    float GainAt(double t) const
    {
        float gain = 0.0f;
        for (const auto& s : segments) {
            if (t < s.start || t > s.end || s.table.empty()) {
                continue;
            }
            if (s.table.size() == 1 || s.end <= s.start) {
                gain = std::max(gain, s.table.front());
                continue;
            }
            const double pos = (t - s.start) / (s.end - s.start) * static_cast<double>(s.table.size() - 1);
            const size_t i = std::min(static_cast<size_t>(pos), s.table.size() - 2);
            const double u = std::clamp(pos - static_cast<double>(i), 0.0, 1.0);
            gain = std::max(gain, static_cast<float>(s.table[i] + (s.table[i + 1] - s.table[i]) * u));
        }
        return gain;
    }

    //! Mixes `wet` back towards `dry` by the amount at each sample's time:
    //! out = dry + amount * (wet - dry). `times` has the timeline time of each sample.
    void Blend(const float* const* dry, float* const* wet, unsigned channels, const double* times, size_t count) const
    {
        for (size_t i = 0; i < count; ++i) {
            const float g = GainAt(times[i]);
            if (g >= 1.0f) {
                continue;
            }
            for (unsigned c = 0; c < channels; ++c) {
                wet[c][i] = dry[c][i] + g * (wet[c][i] - dry[c][i]);
            }
        }
    }
};
