/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

// daw/main: DSP for the modulation effects: Tremolo, Auto Pan, Vibrato, Flanger and Chorus.
// All of them run per track with both channels together (StereoRealtimeEffect), so the right
// channel's LFO can be offset ("stereo spread"). Buffers are allocated in init() only.

#include <array>
#include <cstddef>
#include <vector>

namespace au::effects {
namespace modulation {
enum Shape { Sine = 0, Triangle, Square, NumShapes };

//! LFO value -1..1 at `phase` (cycles; any real number). Square is slightly rounded (no clicks).
float lfo(int shape, double phase);

//! A delay line read at fractional delays (cubic Hermite interpolation)
class DelayLine
{
public:
    void allocate(size_t maxDelaySamples);
    void clear();
    void push(float x);
    //! The sample written `delay` samples before the last push (delay >= 1)
    float read(double delay) const;
    size_t capacity() const { return m_buffer.size(); }

private:
    std::vector<float> m_buffer;
    size_t m_mask = 0;
    size_t m_write = 0;
};

//! One-pole smoothing coefficient for a time constant in seconds
float smoothingCoef(double seconds, double sampleRate);
}

// ---- Tremolo: volume goes up and down

struct TremoloSettings
{
    static constexpr double rateDefault = 5.0;      // Hz
    static constexpr double depthDefault = 50.0;    // %
    static constexpr int shapeDefault = modulation::Sine;
    static constexpr double spreadDefault = 0.0;    // degrees between left and right

    double mRate { rateDefault };
    double mDepth { depthDefault };
    int mShape { shapeDefault };
    double mSpread { spreadDefault };
};
bool operator==(const TremoloSettings& a, const TremoloSettings& b);
inline bool operator!=(const TremoloSettings& a, const TremoloSettings& b) { return !(a == b); }

struct TremoloState
{
    double sampleRate = 44100.0;
    unsigned channels = 1;
    double phase = 0.0;
};

struct TremoloDsp
{
    static void init(TremoloState& s, const TremoloSettings&, double sampleRate, unsigned channels);
    static void reset(TremoloState& s);
    static void process(TremoloState& s, const TremoloSettings& settings, const float* const* in, float* const* out, size_t n);
    //! Gain 0..1 for an LFO value -1..1
    static float gain(float lfoValue, double depthPercent);
};

// ---- Auto Pan: the sound moves between left and right

struct AutoPanSettings
{
    static constexpr double rateDefault = 0.5;      // Hz
    static constexpr double depthDefault = 80.0;    // % of the way to each side
    static constexpr int shapeDefault = modulation::Sine;

    double mRate { rateDefault };
    double mDepth { depthDefault };
    int mShape { shapeDefault };
};
bool operator==(const AutoPanSettings& a, const AutoPanSettings& b);
inline bool operator!=(const AutoPanSettings& a, const AutoPanSettings& b) { return !(a == b); }

struct AutoPanState
{
    double sampleRate = 44100.0;
    unsigned channels = 1;
    double phase = 0.0;
};

struct AutoPanDsp
{
    static void init(AutoPanState& s, const AutoPanSettings&, double sampleRate, unsigned channels);
    static void reset(AutoPanState& s);
    static void process(AutoPanState& s, const AutoPanSettings& settings, const float* const* in, float* const* out, size_t n);
    //! Left/right gains for a position -1 (left) .. 1 (right); both 1 in the centre
    static void gains(float position, float& left, float& right);
};

// ---- Vibrato: pitch goes up and down (a modulated delay)

struct VibratoSettings
{
    static constexpr double rateDefault = 5.0;      // Hz
    static constexpr double depthDefault = 25.0;    // cents (peak pitch change)
    static constexpr double spreadDefault = 0.0;    // degrees
    static constexpr double mixDefault = 100.0;     // %

    double mRate { rateDefault };
    double mDepth { depthDefault };
    double mSpread { spreadDefault };
    double mMix { mixDefault };
};
bool operator==(const VibratoSettings& a, const VibratoSettings& b);
inline bool operator!=(const VibratoSettings& a, const VibratoSettings& b) { return !(a == b); }

struct VibratoState
{
    static constexpr double maxSwingSeconds = 0.02;
    double sampleRate = 44100.0;
    unsigned channels = 1;
    double phase = 0.0;
    float swing = -1.0f;        // smoothed swing in samples; < 0 = not set yet
    float smooth = 0.0f;
    std::array<modulation::DelayLine, 2> lines;
};

struct VibratoDsp
{
    static void init(VibratoState& s, const VibratoSettings&, double sampleRate, unsigned channels);
    static void reset(VibratoState& s);
    static void process(VibratoState& s, const VibratoSettings& settings, const float* const* in, float* const* out, size_t n);
    //! Delay swing (seconds) that gives `cents` of peak pitch change at `rateHz` (capped at 20 ms)
    static double swingSeconds(double cents, double rateHz);
};

// ---- Flanger: a short, sweeping delay mixed with the dry sound (with feedback)

struct FlangerSettings
{
    static constexpr double delayDefault = 2.5;     // ms (centre of the sweep)
    static constexpr double depthDefault = 70.0;    // %
    static constexpr double rateDefault = 0.25;     // Hz
    static constexpr double feedbackDefault = 50.0; // %, -95..95
    static constexpr double spreadDefault = 90.0;   // degrees
    static constexpr double mixDefault = 50.0;      // %

    double mDelay { delayDefault };
    double mDepth { depthDefault };
    double mRate { rateDefault };
    double mFeedback { feedbackDefault };
    double mSpread { spreadDefault };
    double mMix { mixDefault };
};
bool operator==(const FlangerSettings& a, const FlangerSettings& b);
inline bool operator!=(const FlangerSettings& a, const FlangerSettings& b) { return !(a == b); }

struct FlangerState
{
    static constexpr double maxDelaySeconds = 0.045;
    double sampleRate = 44100.0;
    unsigned channels = 1;
    double phase = 0.0;
    float centre = -1.0f;       // smoothed centre delay in samples
    float smooth = 0.0f;
    std::array<float, 2> last {};   // last wet sample per channel (feedback)
    std::array<modulation::DelayLine, 2> lines;
};

struct FlangerDsp
{
    static void init(FlangerState& s, const FlangerSettings&, double sampleRate, unsigned channels);
    static void reset(FlangerState& s);
    static void process(FlangerState& s, const FlangerSettings& settings, const float* const* in, float* const* out, size_t n);
    //! Delay in ms for an LFO value: the centre times up to 2 octaves either way at 100 % depth
    static double delayMs(double centreMs, double depthPercent, float lfoValue);
};

// ---- Chorus: several slowly drifting delayed copies

struct ChorusSettings
{
    static constexpr double voicesDefault = 3.0;    // 1..4
    static constexpr double delayDefault = 15.0;    // ms
    static constexpr double depthDefault = 40.0;    // %
    static constexpr double rateDefault = 0.8;      // Hz
    static constexpr double spreadDefault = 90.0;   // degrees
    static constexpr double mixDefault = 50.0;      // %

    double mVoices { voicesDefault };
    double mDelay { delayDefault };
    double mDepth { depthDefault };
    double mRate { rateDefault };
    double mSpread { spreadDefault };
    double mMix { mixDefault };
};
bool operator==(const ChorusSettings& a, const ChorusSettings& b);
inline bool operator!=(const ChorusSettings& a, const ChorusSettings& b) { return !(a == b); }

struct ChorusState
{
    static constexpr int maxVoices = 4;
    static constexpr double maxDelaySeconds = 0.06;
    double sampleRate = 44100.0;
    unsigned channels = 1;
    std::array<double, maxVoices> phases {};
    float centre = -1.0f;       // smoothed centre delay in samples
    float smooth = 0.0f;
    std::array<modulation::DelayLine, 2> lines;
};

struct ChorusDsp
{
    static void init(ChorusState& s, const ChorusSettings&, double sampleRate, unsigned channels);
    static void reset(ChorusState& s);
    static void process(ChorusState& s, const ChorusSettings& settings, const float* const* in, float* const* out, size_t n);
};
}
