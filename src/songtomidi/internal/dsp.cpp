/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "dsp.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <exception>
#include <mutex>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace au::songtomidi::dsp {
namespace {
constexpr double PI = 3.14159265358979323846;
}

Fft::Fft(size_t size)
    : m_size(size), m_twiddles(size / 2), m_reversed(size)
{
    for (size_t i = 0; i < size / 2; ++i) {
        const double a = -2.0 * PI * static_cast<double>(i) / static_cast<double>(size);
        m_twiddles[i] = { static_cast<float>(std::cos(a)), static_cast<float>(std::sin(a)) };
    }
    for (size_t i = 1; i < size; ++i) {
        m_reversed[i] = (m_reversed[i >> 1] >> 1) | ((i & 1) ? size >> 1 : 0);
    }
}

void Fft::run(std::complex<float>* data) const
{
    for (size_t i = 0; i < m_size; ++i) {
        if (i < m_reversed[i]) {
            std::swap(data[i], data[m_reversed[i]]);
        }
    }
    for (size_t half = 1; half < m_size; half *= 2) {
        const size_t step = m_size / (2 * half);
        for (size_t base = 0; base < m_size; base += 2 * half) {
            for (size_t k = 0; k < half; ++k) {
                const std::complex<float> w = m_twiddles[k * step];
                const std::complex<float> b = data[base + k + half];
                // Written out: operator* also checks for NaN, which is slow
                const std::complex<float> t { w.real() * b.real() - w.imag() * b.imag(),
                                              w.real() * b.imag() + w.imag() * b.real() };
                data[base + k + half] = data[base + k] - t;
                data[base + k] += t;
            }
        }
    }
}

size_t frameCount(size_t samples, size_t hop)
{
    return samples / hop + 1;
}

void powerFrames(const std::vector<float>& audio, size_t window, size_t fftSize, size_t hop, int threads,
                 const std::function<void(size_t, const float*)>& use)
{
    const Fft fft(fftSize);
    std::vector<float> hann(window);
    for (size_t i = 0; i < window; ++i) {
        hann[i] = static_cast<float>((0.5 - 0.5 * std::cos(2.0 * PI * static_cast<double>(i) / static_cast<double>(window)))
                                     / (0.5 * static_cast<double>(window)));
    }
    const size_t frames = frameCount(audio.size(), hop);
    constexpr size_t BATCH = 64;
    parallel((frames + BATCH - 1) / BATCH, threads, [&](size_t batch) {
        std::vector<std::complex<float> > buffer(fftSize);
        std::vector<float> power(fftSize / 2 + 1);
        for (size_t f = batch * BATCH; f < std::min(frames, (batch + 1) * BATCH); ++f) {
            std::fill(buffer.begin(), buffer.end(), std::complex<float> {});
            const long long first = static_cast<long long>(f * hop) - static_cast<long long>(window / 2);
            for (size_t i = 0; i < window; ++i) {
                const long long at = first + static_cast<long long>(i);
                if (at >= 0 && at < static_cast<long long>(audio.size())) {
                    buffer[i] = audio[static_cast<size_t>(at)] * hann[i];
                }
            }
            fft.run(buffer.data());
            for (size_t i = 0; i < power.size(); ++i) {
                power[i] = std::norm(buffer[i]);
            }
            use(f, power.data());
        }
        return true;
    });
}

std::vector<float> resample(const std::vector<float>& audio, double fromRate, double toRate)
{
    if (audio.empty() || fromRate <= 0.0 || toRate <= 0.0 || std::abs(fromRate - toRate) < 1e-9) {
        return audio;
    }
    const double ratio = fromRate / toRate;
    const double cutoff = std::min(1.0, 1.0 / ratio) * 0.97;
    constexpr int ZERO_CROSSINGS = 16;
    const double reach = ZERO_CROSSINGS / cutoff;
    // The kernel, tabulated finely enough that interpolating between entries is inaudible
    constexpr int PER_SAMPLE = 512;
    std::vector<float> table(static_cast<size_t>(reach * PER_SAMPLE) + 2);
    for (size_t i = 0; i < table.size(); ++i) {
        const double x = static_cast<double>(i) / PER_SAMPLE;
        const double w = x >= reach ? 0.0 : 0.5 + 0.5 * std::cos(PI * x / reach);
        const double s = x < 1e-9 ? 1.0 : std::sin(PI * x * cutoff) / (PI * x * cutoff);
        table[i] = static_cast<float>(cutoff * s * w);
    }
    std::vector<float> out(static_cast<size_t>(std::ceil(static_cast<double>(audio.size()) / ratio)));
    for (size_t i = 0; i < out.size(); ++i) {
        const double centre = static_cast<double>(i) * ratio;
        const long long first = std::max<long long>(0, static_cast<long long>(std::ceil(centre - reach)));
        const long long last = std::min<long long>(static_cast<long long>(audio.size()) - 1,
                                                   static_cast<long long>(std::floor(centre + reach)));
        double sum = 0.0;
        for (long long k = first; k <= last; ++k) {
            const double x = std::abs(static_cast<double>(k) - centre) * PER_SAMPLE;
            const size_t j = std::min(static_cast<size_t>(x), table.size() - 2);
            const float part = static_cast<float>(x - static_cast<double>(j));
            sum += audio[static_cast<size_t>(k)] * (table[j] + (table[j + 1] - table[j]) * part);
        }
        out[i] = static_cast<float>(sum);
    }
    return out;
}

bool parallel(size_t count, int threads, const std::function<bool(size_t)>& job)
{
    std::atomic<size_t> next { 0 };
    std::atomic<bool> stopped { false };
    std::exception_ptr error;
    std::mutex errorMutex;
    const auto work = [&]() {
#ifdef _WIN32
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
        try {
            for (size_t i = next++; i < count && !stopped; i = next++) {
                if (!job(i)) {
                    stopped = true;
                }
            }
        } catch (...) {
            const std::lock_guard<std::mutex> lock(errorMutex);
            error = std::current_exception();
            stopped = true;
        }
    };
    std::vector<std::thread> pool;
    const size_t wanted = std::min(count, static_cast<size_t>(std::max(1, threads)));
    for (size_t i = 0; i < wanted; ++i) {
        pool.emplace_back(work);
    }
    for (std::thread& t : pool) {
        t.join();
    }
    if (error) {
        std::rethrow_exception(error);
    }
    return !stopped;
}

double median(std::vector<float>& values)
{
    if (values.empty()) {
        return 0.0;
    }
    const size_t mid = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + static_cast<long>(mid), values.end());
    const double high = values[mid];
    if (values.size() % 2) {
        return high;
    }
    return (high + *std::max_element(values.begin(), values.begin() + static_cast<long>(mid))) / 2.0;
}

double percentile(std::vector<float> values, double percent)
{
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const double at = percent / 100.0 * static_cast<double>(values.size() - 1);
    const size_t low = static_cast<size_t>(at);
    const size_t high = std::min(low + 1, values.size() - 1);
    return values[low] + (values[high] - values[low]) * (at - static_cast<double>(low));
}
}
