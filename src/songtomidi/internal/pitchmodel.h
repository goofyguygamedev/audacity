/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI (ADR-0029): runs Spotify's Basic Pitch note model (Apache-2.0 weights,
* share/transcription) in plain C++, so no machine-learning runtime is needed. Pure C++
*/
#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace au::songtomidi {
//! How strongly each piano key (MIDI 21..108) sounds and starts, every HOP samples at RATE
struct PitchActivations {
    static constexpr int KEYS = 88;
    static constexpr int LOWEST_KEY = 21;

    size_t frames = 0;
    std::vector<float> sounding; //!< frames x KEYS, 0..1
    std::vector<float> starting;
};

class PitchModel
{
public:
    static constexpr double RATE = 22050.0;
    static constexpr size_t HOP = 256;

    //! The weights file; false if it isn't one
    bool load(const std::string& path);
    bool isLoaded() const { return m_loaded; }

    //! `audio`: mono at RATE. `progress` (0..1) may return false to stop; then the result has no frames
    PitchActivations run(const std::vector<float>& audio, int threads, const std::function<bool(double)>& progress) const;

    //! One window of WINDOW samples -> WINDOW_FRAMES x KEYS sounding and starting values
    static constexpr size_t WINDOW = 43844;
    static constexpr size_t WINDOW_FRAMES = 172;
    void runWindow(const float* audio, float* sounding, float* starting) const;

private:
    struct Conv {
        int out = 0, in = 0, timeSize = 0, pitchSize = 0, stride = 1, timePad = 0, pitchPad = 0;
        std::vector<float> kernel, bias;
        //! in: channels x WINDOW_FRAMES x width
        std::vector<float> run(const std::vector<float>& input, size_t width) const;
    };

    std::vector<float> spectrogram(const float* audio) const; //!< WINDOW_FRAMES x BINS

    bool m_loaded = false;
    std::vector<float> m_filterA, m_filterB, m_lowPass, m_binGain;
    float m_normScale = 1.0f;
    float m_normOffset = 0.0f;
    std::array<Conv, 6> m_convs;
};
}
