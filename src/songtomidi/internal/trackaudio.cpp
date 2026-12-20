/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "trackaudio.h"

#include "au3-mixer/AudioIOSequences.h"
#include "au3-mixer/Mix.h"

std::vector<float> au::songtomidi::readTrackAudio(const std::shared_ptr<PlayableSequence>& sequence, double start, double end, double rate,
                                                  const std::atomic<bool>& stop)
{
    constexpr size_t BLOCK = 16384;
    Mixer::Inputs inputs;
    inputs.emplace_back(sequence, Mixer::Stages {});
    Mixer mixer(std::move(inputs), std::nullopt, true, Mixer::WarpOptions { static_cast<const BoundedEnvelope*>(nullptr) },
                start, end, 1, BLOCK, false, rate, floatSample, true, nullptr, Mixer::ApplyVolume::Discard);
    std::vector<float> audio;
    audio.reserve(static_cast<size_t>((end - start) * rate) + BLOCK);
    while (!stop) {
        const size_t n = mixer.Process();
        if (n == 0) {
            break;
        }
        const float* block = reinterpret_cast<const float*>(mixer.GetBuffer());
        audio.insert(audio.end(), block, block + n);
    }
    return audio;
}
