/*
* Audacity: A Digital Audio Editor
*
* daw/main: audio to MIDI (ADR-0029): the few signal helpers it needs. Pure C++
*/
#pragma once

#include <complex>
#include <cstddef>
#include <functional>
#include <vector>

namespace au::songtomidi::dsp {
//! In-place FFT of a fixed power-of-two size. One instance can be shared by threads
class Fft
{
public:
    explicit Fft(size_t size);
    size_t size() const { return m_size; }
    void run(std::complex<float>* data) const;

private:
    size_t m_size = 0;
    std::vector<std::complex<float> > m_twiddles;
    std::vector<size_t> m_reversed;
};

//! |FFT|^2 of a Hann-windowed frame centred on every `hop`-th sample (silence outside the audio).
//! `use(frame, power)` gets fftSize/2+1 values; frames come in any order, from `threads` threads
void powerFrames(const std::vector<float>& audio, size_t window, size_t fftSize, size_t hop, int threads,
                 const std::function<void(size_t, const float*)>& use);
size_t frameCount(size_t samples, size_t hop);

//! Windowed-sinc resampling
std::vector<float> resample(const std::vector<float>& audio, double fromRate, double toRate);

//! Runs job(0..count-1) on up to `threads` low-priority threads; a job returning false stops the rest.
//! @return false if stopped
bool parallel(size_t count, int threads, const std::function<bool(size_t)>& job);

double median(std::vector<float>& values); //!< reorders `values`
double percentile(std::vector<float> values, double percent);
}
