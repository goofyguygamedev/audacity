/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: effect curves in exports
 */
#include "EffectCurveInstance.h"

#include <algorithm>

EffectCurveInstance::EffectCurveInstance(std::shared_ptr<EffectInstance> inner, std::shared_ptr<const EffectCurveSchedule> schedule,
                                         double startTime)
    : m_inner{std::move(inner)}
    , m_schedule{std::move(schedule)}
    , m_startTime{startTime}
{
}

size_t EffectCurveInstance::GetBlockSize() const
{
    return m_inner->GetBlockSize();
}

size_t EffectCurveInstance::SetBlockSize(size_t maxBlockSize)
{
    return m_inner->SetBlockSize(maxBlockSize);
}

unsigned EffectCurveInstance::GetAudioInCount() const
{
    return m_inner->GetAudioInCount();
}

unsigned EffectCurveInstance::GetAudioOutCount() const
{
    return m_inner->GetAudioOutCount();
}

size_t EffectCurveInstance::GetTailSize() const
{
    return m_inner->GetTailSize();
}

EffectInstance::SampleCount EffectCurveInstance::GetLatency(const EffectSettings& settings, double sampleRate) const
{
    return m_inner->GetLatency(settings, sampleRate);
}

bool EffectCurveInstance::NeedsDither() const
{
    return m_inner->NeedsDither();
}

bool EffectCurveInstance::ProcessInitialize(EffectSettings& settings, double sampleRate, ChannelNames chanMap)
{
    m_rate = sampleRate > 0 ? sampleRate : 44100.0;
    m_position = 0;
    return m_inner->ProcessInitialize(settings, sampleRate, chanMap);
}

bool EffectCurveInstance::ProcessFinalize() noexcept
{
    return m_inner->ProcessFinalize();
}

size_t EffectCurveInstance::ProcessBlock(EffectSettings& settings, const float* const* inBlock, float* const* outBlock, size_t blockLen)
{
    const unsigned inCount = std::max(1u, m_inner->GetAudioInCount());
    const unsigned outCount = m_inner->GetAudioOutCount();
    if (m_dry.size() < inCount) {
        m_dry.resize(inCount);
    }
    for (unsigned c = 0; c < inCount; ++c) {
        m_dry[c].assign(inBlock[c], inBlock[c] + blockLen);
    }

    const size_t processed = std::min(m_inner->ProcessBlock(settings, inBlock, outBlock, blockLen), blockLen);

    m_times.resize(processed);
    for (size_t i = 0; i < processed; ++i) {
        m_times[i] = m_startTime + static_cast<double>(m_position + i) / m_rate;
    }
    // An effect with more outputs than inputs (mono in, stereo out) gets its last input as the dry signal
    std::vector<const float*> dry(outCount);
    for (unsigned c = 0; c < outCount; ++c) {
        dry[c] = m_dry[std::min(c, inCount - 1)].data();
    }
    if (m_schedule) {
        m_schedule->Blend(dry.data(), outBlock, outCount, m_times.data(), processed);
    } else {
        for (unsigned c = 0; c < outCount; ++c) {
            std::copy_n(dry[c], processed, outBlock[c]);
        }
    }
    m_position += blockLen;
    return processed;
}
