/*  SPDX-License-Identifier: GPL-2.0-or-later */
/*!********************************************************************

  Audacity: A Digital Audio Editor

  @file Metronome.h
  @brief Header-only, allocation-free (after Prepare) metronome click generator.

  daw/main fork addition. Design: .ai/notes/musical-time.md (local).

  Used on the AudioIO producer thread: Prepare() runs on the main thread before the
  stream starts; Render() and Reset() never allocate, lock, or log.

**********************************************************************/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace metronome {
//! Length of one beat in seconds. Tempo is in quarter notes per minute (as in
//! ProjectTimeSignature); the beat unit is the time signature's lower value.
inline double BeatDuration(double tempo, int lower)
{
    return (60.0 / tempo) * (4.0 / lower);
}

//! Calls fn(frameOffset, isAccent) for every beat whose time tb satisfies
//! t0 <= tb < t0 + frames * secondsPerFrame, with frameOffset = floor((tb - t0) / secondsPerFrame).
//! Consecutive calls whose t0 equals the previous end time never report a beat twice
//! or drop one. Beats before time 0 are ignored. Beat 0 of every bar is the accent.
template<typename Fn>
void ForEachBeat(double t0, double secondsPerFrame, size_t frames,
                 double tempo, int upper, int lower, Fn&& fn)
{
    if (!(tempo > 0.0) || upper <= 0 || lower <= 0 || !(secondsPerFrame > 0.0) || frames == 0
        || !std::isfinite(t0)) {
        return;
    }
    const double beat = BeatDuration(tempo, lower);
    const double t1 = t0 + frames * secondsPerFrame;

    long long k = static_cast<long long>(std::ceil(t0 / beat));
    // Make the half-open interval test exact against the same k * beat products
    while (k > 0 && (k - 1) * beat >= t0) {
        --k;
    }
    while (k * beat < t0) {
        ++k;
    }
    if (k < 0) {
        k = 0;
    }

    for (;; ++k) {
        const double tb = k * beat;
        if (tb >= t1) {
            break;
        }
        // The small epsilon stops floating-point noise (23999.9999999 for 24000) from
        // moving a beat that falls exactly on a frame boundary back by one frame
        auto offset = static_cast<size_t>(std::floor((tb - t0) / secondsPerFrame + 1e-7));
        if (offset >= frames) {
            offset = frames - 1; // rounding guard: tb < t1 guarantees it belongs here
        }
        fn(offset, (k % upper) == 0);
    }
}

//! A short decaying sine "tick": 1 ms linear attack, exponential decay to about -60 dB.
inline std::vector<float> MakeClick(double rate, double frequency, float amplitude,
                                    double durationSecs = 0.03)
{
    const auto n = static_cast<size_t>(std::max(1.0, rate * durationSecs));
    const auto attack = std::max<size_t>(1, static_cast<size_t>(rate * 0.001));
    const double decay = std::log(1000.0) / durationSecs;
    const double twoPi = 6.283185307179586;
    std::vector<float> click(n);
    for (size_t i = 0; i < n; ++i) {
        const double t = i / rate;
        const double env = std::exp(-decay * t) * (i < attack ? double(i) / attack : 1.0);
        click[i] = static_cast<float>(amplitude * env * std::sin(twoPi * frequency * t));
    }
    return click;
}

class Metronome
{
public:
    //! Main thread, before the stream starts. Allocates.
    void Prepare(double rate)
    {
        mAccent = MakeClick(rate, 1500.0, 1.0f);
        mNormal = MakeClick(rate, 1000.0, 0.6f);
        Reset();
    }

    //! Stops any click in progress. Real-time safe.
    void Reset()
    {
        mCurrent = nullptr;
        mPos = 0;
    }

    //! Adds clicks for `frames` frames starting at track time t0 into out[0, frames).
    //! A click that's still sounding from the previous call continues seamlessly.
    //! Real-time safe.
    void Render(float* out, size_t frames, double t0, double secondsPerFrame,
                double tempo, int upper, int lower, float gain)
    {
        size_t cursor = 0;
        auto renderTo = [&](size_t end) {
            if (mCurrent) {
                const auto size = mCurrent->size();
                while (cursor < end && mPos < size) {
                    out[cursor++] += gain * (*mCurrent)[mPos++];
                }
                if (mPos >= size) {
                    Reset();
                }
            }
            cursor = end;
        };
        ForEachBeat(t0, secondsPerFrame, frames, tempo, upper, lower,
                    [&](size_t offset, bool accent) {
            renderTo(offset);
            mCurrent = accent ? &mAccent : &mNormal;
            mPos = 0;
        });
        renderTo(frames);
    }

private:
    std::vector<float> mAccent;
    std::vector<float> mNormal;
    const std::vector<float>* mCurrent{ nullptr };
    size_t mPos{ 0 };
};
} // namespace metronome
