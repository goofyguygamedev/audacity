/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: effect curves in exports, see `.ai/DECISIONS.md` (ADR-0015, effect curves)
 */
#pragma once

#include "au3-components/EffectInterface.h"
#include "au3-realtime-effects/EffectCurveSchedule.h"

#include <memory>
#include <vector>

//! Wraps the instance of a curve-driven effect for offline rendering (export): its output is mixed
//! with its input by the curve's amount at each sample's time, counted from `startTime` at the
//! rate given to `ProcessInitialize`. Playback does the same in `RealtimeEffectManager::Process`.
class EFFECTS_API EffectCurveInstance final : public EffectInstance
{
public:
    EffectCurveInstance(std::shared_ptr<EffectInstance> inner, std::shared_ptr<const EffectCurveSchedule> schedule, double startTime);

    size_t GetBlockSize() const override;
    size_t SetBlockSize(size_t maxBlockSize) override;
    unsigned GetAudioInCount() const override;
    unsigned GetAudioOutCount() const override;
    size_t GetTailSize() const override;
    SampleCount GetLatency(const EffectSettings& settings, double sampleRate) const override;
    bool NeedsDither() const override;
    bool ProcessInitialize(EffectSettings& settings, double sampleRate, ChannelNames chanMap) override;
    bool ProcessFinalize() noexcept override;
    size_t ProcessBlock(EffectSettings& settings, const float* const* inBlock, float* const* outBlock, size_t blockLen) override;

private:
    const std::shared_ptr<EffectInstance> m_inner;
    const std::shared_ptr<const EffectCurveSchedule> m_schedule;
    const double m_startTime;
    double m_rate = 44100.0;
    uint64_t m_position = 0;
    std::vector<std::vector<float> > m_dry;
    std::vector<double> m_times;
};
