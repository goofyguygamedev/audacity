/*
* Audacity: A Digital Audio Editor
*
* daw/main: the network of Basic Pitch (Bittner et al., "A Lightweight Instrument-Agnostic Model for
* Polyphonic Note Transcription and Multipitch Estimation", ICASSP 2022), written out by hand from its
* published graph: a constant-Q spectrogram, copies of it shifted by the harmonics, six convolutions.
*/
#include "pitchmodel.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "dsp.h"

namespace au::songtomidi {
namespace {
constexpr size_t OCTAVES = 9;
constexpr size_t FILTERS = 36; //!< per octave: three bins a semitone
constexpr size_t FILTER_LENGTH = 256;
constexpr size_t BINS = 309;         //!< of the spectrogram
constexpr size_t STACKED_BINS = 264; //!< of the harmonic stack: 88 keys x 3
//! The stack's channels: an octave below, the pitch itself, then its 2nd to 7th harmonics, in bins
constexpr std::array<int, 8> HARMONIC_SHIFTS { -36, 0, 36, 57, 72, 84, 93, 101 };

void sigmoid(std::vector<float>& v)
{
    for (float& x : v) {
        x = 1.0f / (1.0f + std::exp(-x));
    }
}

void relu(std::vector<float>& v)
{
    for (float& x : v) {
        x = std::max(0.0f, x);
    }
}
}

bool PitchModel::load(const std::string& path)
{
    m_loaded = false;
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    char magic[4] = {};
    if (!file.read(magic, 4) || std::memcmp(magic, "BPW1", 4) != 0) {
        return false;
    }
    bool ok = true;
    const auto read = [&](std::vector<float>& to, size_t count) {
        to.resize(count);
        ok = ok && file.read(reinterpret_cast<char*>(to.data()), static_cast<std::streamsize>(count * sizeof(float)));
    };
    read(m_filterA, FILTERS * FILTER_LENGTH);
    read(m_filterB, FILTERS * FILTER_LENGTH);
    read(m_lowPass, FILTER_LENGTH);
    read(m_binGain, BINS);
    std::vector<float> norm;
    read(norm, 2);
    m_normScale = norm[0];
    m_normOffset = norm[1];

    // out, in, time size, pitch size, pitch stride, time padding, pitch padding
    const int shapes[6][7] = {
        { 8, 8, 3, 39, 1, 1, 19 },
        { 1, 8, 5, 5, 1, 2, 2 },
        { 32, 1, 7, 7, 3, 3, 2 },
        { 1, 32, 7, 3, 1, 3, 1 },
        { 32, 8, 5, 5, 3, 2, 1 },
        { 1, 33, 3, 3, 1, 1, 1 },
    };
    for (size_t i = 0; i < m_convs.size(); ++i) {
        Conv& c = m_convs[i];
        const int* s = shapes[i];
        c.out = s[0];
        c.in = s[1];
        c.timeSize = s[2];
        c.pitchSize = s[3];
        c.stride = s[4];
        c.timePad = s[5];
        c.pitchPad = s[6];
        read(c.kernel, static_cast<size_t>(c.out * c.in * c.timeSize * c.pitchSize));
        read(c.bias, static_cast<size_t>(c.out));
    }
    m_loaded = ok && file.peek() == std::char_traits<char>::eof();
    return m_loaded;
}

std::vector<float> PitchModel::Conv::run(const std::vector<float>& input, size_t width) const
{
    const size_t outWidth = (width + 2 * static_cast<size_t>(pitchPad) - static_cast<size_t>(pitchSize)) / static_cast<size_t>(stride) + 1;
    std::vector<float> output(static_cast<size_t>(out) * WINDOW_FRAMES * outWidth);
    for (size_t o = 0; o < static_cast<size_t>(out); ++o) {
        std::fill_n(output.begin() + static_cast<long>(o * WINDOW_FRAMES * outWidth), WINDOW_FRAMES * outWidth, bias[o]);
    }
    // For each input row, the values under every position of the kernel, side by side, so the inner loop
    // is a plain multiply-add over neighbouring floats that compilers vectorise
    const size_t size = static_cast<size_t>(pitchSize);
    std::vector<float> lanes(size * outWidth);
    for (size_t i = 0; i < static_cast<size_t>(in); ++i) {
        for (size_t t = 0; t < WINDOW_FRAMES; ++t) {
            const float* row = input.data() + (i * WINDOW_FRAMES + t) * width;
            for (size_t k = 0; k < size; ++k) {
                for (size_t f = 0; f < outWidth; ++f) {
                    const long long at = static_cast<long long>(f * static_cast<size_t>(stride) + k) - pitchPad;
                    lanes[k * outWidth + f] = at >= 0 && at < static_cast<long long>(width) ? row[at] : 0.0f;
                }
            }
            for (int kt = 0; kt < timeSize; ++kt) {
                const long long target = static_cast<long long>(t) + timePad - kt;
                if (target < 0 || target >= static_cast<long long>(WINDOW_FRAMES)) {
                    continue;
                }
                for (size_t o = 0; o < static_cast<size_t>(out); ++o) {
                    float* to = output.data() + (o * WINDOW_FRAMES + static_cast<size_t>(target)) * outWidth;
                    const float* weights = kernel.data()
                                           + ((o * static_cast<size_t>(in) + i) * static_cast<size_t>(timeSize) + static_cast<size_t>(kt)) * size;
                    for (size_t k = 0; k < size; ++k) {
                        const float w = weights[k];
                        const float* lane = lanes.data() + k * outWidth;
                        for (size_t f = 0; f < outWidth; ++f) {
                            to[f] += w * lane[f];
                        }
                    }
                }
            }
        }
    }
    return output;
}

std::vector<float> PitchModel::spectrogram(const float* audio) const
{
    std::vector<float> result(WINDOW_FRAMES * BINS);
    std::vector<float> signal(audio, audio + WINDOW);
    constexpr size_t HALF = FILTER_LENGTH / 2;
    constexpr size_t DROPPED = OCTAVES * FILTERS - BINS; //!< the lowest bins, below the piano
    const auto dot = [](const float* a, const float* b) {
        float lanes[8] = {};
        for (size_t i = 0; i < FILTER_LENGTH; i += 8) {
            for (size_t k = 0; k < 8; ++k) {
                lanes[k] += a[i + k] * b[i + k];
            }
        }
        float sum = 0.0f;
        for (const float l : lanes) {
            sum += l;
        }
        return sum;
    };

    for (size_t octave = 0; octave < OCTAVES; ++octave) {
        // Mirrored edges
        const size_t n = signal.size();
        std::vector<float> padded(n + 2 * HALF);
        std::copy(signal.begin(), signal.end(), padded.begin() + HALF);
        for (size_t i = 0; i < HALF; ++i) {
            padded[HALF - 1 - i] = signal[std::min(n - 1, i + 1)];
            padded[HALF + n + i] = signal[n - 2 - std::min(n - 2, i)];
        }
        const size_t hop = HOP >> octave;
        const size_t firstBin = (OCTAVES - 1 - octave) * FILTERS;
        for (size_t t = 0; t < WINDOW_FRAMES; ++t) {
            const float* at = padded.data() + t * hop;
            for (size_t b = 0; b < FILTERS; ++b) {
                if (firstBin + b < DROPPED) {
                    continue;
                }
                const float x = dot(at, m_filterA.data() + b * FILTER_LENGTH);
                const float y = dot(at, m_filterB.data() + b * FILTER_LENGTH);
                const size_t bin = firstBin + b - DROPPED;
                result[t * BINS + bin] = (x * x + y * y) * m_binGain[bin] * m_binGain[bin];
            }
        }
        // Half the rate for the octave below
        constexpr size_t PAD = HALF - 1;
        std::vector<float> wide(n + 2 * PAD);
        std::copy(signal.begin(), signal.end(), wide.begin() + PAD);
        std::vector<float> half((wide.size() - FILTER_LENGTH) / 2 + 1);
        for (size_t i = 0; i < half.size(); ++i) {
            half[i] = dot(wide.data() + 2 * i, m_lowPass.data());
        }
        signal = std::move(half);
    }

    // To decibels, then to 0..1 over the window
    float low = 1e30f;
    float high = -1e30f;
    for (float& v : result) {
        v = 10.0f * 0.4342944622039795f * std::log(v + 1e-10f);
        low = std::min(low, v);
        high = std::max(high, v);
    }
    const float range = high - low;
    for (float& v : result) {
        v = (range > 0.0f ? (v - low) / range : 0.0f) * m_normScale + m_normOffset;
    }
    return result;
}

void PitchModel::runWindow(const float* audio, float* sounding, float* starting) const
{
    const std::vector<float> bins = spectrogram(audio);
    std::vector<float> stack(HARMONIC_SHIFTS.size() * WINDOW_FRAMES * STACKED_BINS, 0.0f);
    for (size_t h = 0; h < HARMONIC_SHIFTS.size(); ++h) {
        for (size_t t = 0; t < WINDOW_FRAMES; ++t) {
            float* to = stack.data() + (h * WINDOW_FRAMES + t) * STACKED_BINS;
            for (size_t f = 0; f < STACKED_BINS; ++f) {
                const long long from = static_cast<long long>(f) + HARMONIC_SHIFTS[h];
                if (from >= 0 && from < static_cast<long long>(BINS)) {
                    to[f] = bins[t * BINS + static_cast<size_t>(from)];
                }
            }
        }
    }

    std::vector<float> contour = m_convs[0].run(stack, STACKED_BINS);
    relu(contour);
    contour = m_convs[1].run(contour, STACKED_BINS);
    sigmoid(contour);
    std::vector<float> notes = m_convs[2].run(contour, STACKED_BINS);
    relu(notes);
    notes = m_convs[3].run(notes, PitchActivations::KEYS);
    sigmoid(notes);
    std::copy(notes.begin(), notes.end(), sounding);

    std::vector<float> attacks = m_convs[4].run(stack, STACKED_BINS);
    relu(attacks);
    notes.insert(notes.end(), attacks.begin(), attacks.end());
    attacks = m_convs[5].run(notes, PitchActivations::KEYS);
    sigmoid(attacks);
    std::copy(attacks.begin(), attacks.end(), starting);
}

PitchActivations PitchModel::run(const std::vector<float>& audio, int threads, const std::function<bool(double)>& progress) const
{
    constexpr size_t KEYS = PitchActivations::KEYS;
    // Windows overlap by 30 frames; the outer 15 on each side, which lack context, are dropped.
    // They must advance by whole frames: the model's own window length isn't a multiple of HOP
    constexpr size_t EDGE = 15;
    constexpr size_t KEPT = WINDOW_FRAMES - 2 * EDGE;
    PitchActivations result;
    const size_t frames = audio.size() / HOP;
    if (!m_loaded || frames == 0) {
        return result;
    }
    const size_t windows = (frames + KEPT - 1) / KEPT;
    result.sounding.assign(windows * KEPT * KEYS, 0.0f);
    result.starting.assign(windows * KEPT * KEYS, 0.0f);

    std::atomic<size_t> done { 0 };
    const bool finished = dsp::parallel(windows, threads, [&](size_t w) {
        std::vector<float> window(WINDOW, 0.0f);
        const long long first = static_cast<long long>(w * KEPT * HOP) - static_cast<long long>(EDGE * HOP);
        for (size_t i = 0; i < WINDOW; ++i) {
            const long long at = first + static_cast<long long>(i);
            if (at >= 0 && at < static_cast<long long>(audio.size())) {
                window[i] = audio[static_cast<size_t>(at)];
            }
        }
        std::vector<float> sounding(WINDOW_FRAMES * KEYS);
        std::vector<float> starting(WINDOW_FRAMES * KEYS);
        runWindow(window.data(), sounding.data(), starting.data());
        const auto keep = [&](const std::vector<float>& from, std::vector<float>& to) {
            std::copy_n(from.begin() + static_cast<long>(EDGE * KEYS), KEPT * KEYS, to.begin() + static_cast<long>(w * KEPT * KEYS));
        };
        keep(sounding, result.sounding);
        keep(starting, result.starting);
        const size_t count = ++done;
        return !progress || progress(static_cast<double>(count) / static_cast<double>(windows));
    });
    if (!finished) {
        return PitchActivations {};
    }
    result.frames = frames;
    result.sounding.resize(frames * KEYS);
    result.starting.resize(frames * KEYS);
    return result;
}
}
