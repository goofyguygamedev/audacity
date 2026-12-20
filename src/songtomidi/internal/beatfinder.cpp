/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "beatfinder.h"

#include <algorithm>
#include <cmath>
#include <complex>

#include "dsp.h"

namespace au::songtomidi {
namespace {
constexpr double PI = 3.14159265358979323846;
constexpr double MIN_TEMPO = 60.0;
constexpr double MAX_TEMPO = 200.0;

//! Pulses per beat, and how much each says for a tempo. A pulse at three per beat speaks against it:
//! it's what 4/3 and 2/3 of the true tempo would show
struct Pulse {
    double perBeat;
    double weight;
};
constexpr Pulse PULSES[] = { { 0.25, 0.3 }, { 0.5, 0.5 }, { 1.0, 1.0 }, { 2.0, 1.0 }, { 3.0, -0.5 }, { 4.0, 0.5 } };

//! Most music is near this tempo; a factor of two away costs about half
double tempoPrior(double tempo)
{
    const double octaves = std::log2(tempo / 118.0) / 0.75;
    return std::exp(-0.5 * octaves * octaves);
}

std::complex<double> pulse(const std::vector<float>& attacks, double hop, double perSecond)
{
    const double step = -2.0 * PI * perSecond * hop;
    const std::complex<double> turn(std::cos(step), std::sin(step));
    std::complex<double> at(1.0, 0.0);
    std::complex<double> sum;
    for (size_t i = 0; i < attacks.size(); ++i) {
        sum += static_cast<double>(attacks[i]) * at;
        at *= turn;
        if ((i & 1023) == 1023) {
            at /= std::abs(at);
        }
    }
    return sum;
}

//! Seconds to the first pulse
double phase(const std::complex<double>& pulse, double period)
{
    const double part = -std::arg(pulse) / (2.0 * PI);
    return (part - std::floor(part)) * period;
}
}

AttackBands attackBands(const std::vector<float>& audio, double rate, int threads)
{
    constexpr double EDGES[AttackBands::COUNT][2] = { { 30, 120 }, { 180, 1000 }, { 1500, 5000 }, { 6000, 15000 } };
    AttackBands bands;
    const size_t hop = std::max<size_t>(1, static_cast<size_t>(rate / 200.0));
    size_t window = 256;
    while (static_cast<double>(window) < rate * 0.02) {
        window *= 2;
    }
    bands.hopSeconds = static_cast<double>(hop) / rate;
    bands.frames = dsp::frameCount(audio.size(), hop);
    for (int b = 0; b < AttackBands::COUNT; ++b) {
        bands.level[b].assign(bands.frames, -100.0f);
        bands.rise[b].assign(bands.frames, 0.0f);
    }
    dsp::powerFrames(audio, window, window, hop, threads, [&](size_t frame, const float* power) {
        const double perBin = rate / static_cast<double>(window);
        for (int b = 0; b < AttackBands::COUNT; ++b) {
            const size_t first = static_cast<size_t>(std::ceil(EDGES[b][0] / perBin));
            const size_t last = std::min(window / 2 + 1, static_cast<size_t>(std::ceil(EDGES[b][1] / perBin)));
            double sum = 1e-10;
            for (size_t i = first; i < last; ++i) {
                sum += power[i];
            }
            bands.level[b][frame] = static_cast<float>(10.0 * std::log10(sum));
        }
    });
    constexpr size_t BACK = 3;
    for (int b = 0; b < AttackBands::COUNT; ++b) {
        for (size_t i = BACK; i < bands.frames; ++i) {
            bands.rise[b][i] = std::max(0.0f, bands.level[b][i] - bands.level[b][i - BACK]);
        }
    }
    return bands;
}

Beat findBeat(const AttackBands& bands, double tempo)
{
    Beat beat;
    const size_t n = bands.frames;
    if (n < 16 || bands.hopSeconds <= 0.0) {
        return beat;
    }
    // All bands together, each as loud as its biggest attack
    std::vector<float> attacks(n, 0.0f);
    for (const std::vector<float>& rise : bands.rise) {
        const float top = *std::max_element(rise.begin(), rise.end());
        if (top > 1.0f) {
            for (size_t i = 0; i < n; ++i) {
                attacks[i] += rise[i] / top;
            }
        }
    }
    double mean = 0.0;
    for (const float a : attacks) {
        mean += a;
    }
    mean /= static_cast<double>(n);
    double energy = 0.0;
    for (float& a : attacks) {
        a -= static_cast<float>(mean);
        energy += static_cast<double>(a) * a;
    }
    if (energy <= 1e-9) {
        return beat;
    }
    const double hop = bands.hopSeconds;

    if (tempo > 0.0) {
        beat.tempo = tempo;
    } else {
        size_t size = 1024;
        while (size < n * 8) {
            size *= 2;
        }
        std::vector<std::complex<float> > spectrum(size);
        std::copy(attacks.begin(), attacks.end(), spectrum.begin());
        dsp::Fft(size).run(spectrum.data());
        const auto strength = [&](double perMinute) {
            const size_t bin = static_cast<size_t>(std::lround(perMinute / 60.0 * hop * static_cast<double>(size)));
            return bin < size / 2 ? static_cast<double>(std::abs(spectrum[bin])) : 0.0;
        };
        double best = 0.0;
        for (double t = MIN_TEMPO; t < MAX_TEMPO; t += 0.02) {
            double score = 0.0;
            for (const Pulse& p : PULSES) {
                score += p.weight * strength(t * p.perBeat);
            }
            score *= tempoPrior(t);
            if (score > best) {
                best = score;
                beat.tempo = t;
            }
        }
        if (beat.tempo <= 0.0) {
            return beat;
        }
        // Exactly: a hundredth of a beat per minute matters after a few minutes
        const auto fit = [&](double t) {
            double sum = 0.0;
            for (const double perBeat : { 1.0, 2.0, 4.0 }) {
                sum += std::abs(pulse(attacks, hop, t / 60.0 * perBeat));
            }
            return sum;
        };
        const double centre = beat.tempo;
        double top = 0.0;
        for (int i = -10; i <= 10; ++i) {
            const double t = centre + i * 0.005;
            const double score = fit(t);
            if (score > top) {
                top = score;
                beat.tempo = t;
            }
        }
        const double whole = std::round(beat.tempo);
        if (fit(whole) > 0.97 * top) {
            beat.tempo = whole;
        }
    }

    const double step = beat.step();
    double strongest = 0.0;
    for (const double perBeat : { 1.0, 2.0, 4.0 }) {
        strongest = std::max(strongest, std::abs(pulse(attacks, hop, beat.tempo / 60.0 * perBeat)));
    }
    beat.strength = strongest / std::sqrt(energy);
    beat.clear = beat.strength > 5.0;
    beat.offset = phase(pulse(attacks, hop, beat.tempo / 60.0 * 4.0), step);
    if (beat.offset > step * 0.8) {
        beat.offset -= step;
    }
    const double onBeat = phase(pulse(attacks, hop, beat.tempo / 60.0), step * 4.0);
    beat.beatStep = (static_cast<int>(std::lround((onBeat - beat.offset) / step)) % 4 + 4) % 4;
    return beat;
}
}
