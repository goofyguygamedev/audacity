/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include <atomic>
#include <type_traits>
#include <utility>
#include <vector>

#include "au3-effects/PerTrackEffect.h"
#include "au3-components/SettingsVisitor.h"

namespace au::effects {
//! daw/main: values the audio thread publishes for an effect's UI (polled with a timer).
struct EffectMonitor
{
    std::atomic<float> level { 0.0f };       // e.g. envelope, 0..1
    std::atomic<float> value { 0.0f };       // e.g. current filter cutoff
    std::atomic<float> extra { 0.0f };       // a third value if needed (e.g. height)
    std::atomic<unsigned> updates { 0 };     // bumped on every processed block
};

namespace detail {
template<typename T, typename = void>
struct HasMonitor : std::false_type {};
template<typename T>
struct HasMonitor<T, std::void_t<decltype(std::declval<T&>().monitor)> > : std::true_type {};
}

//! daw/main: boilerplate for small per-channel effects that run destructively and in realtime
//! (track effect stacks). Each channel gets its own `ChannelState`. `Dsp` provides:
//!   static void init(ChannelState&, const Settings&, double sampleRate);   // main thread, may allocate
//!   static void reset(ChannelState&);                                      // audio thread, no allocation
//!   static void process(ChannelState&, const Settings&, const float* in, float* out, size_t n); // audio thread
//! A ChannelState with an `EffectMonitor* monitor` member gets the instance's monitor (see monitor()).
template<typename Settings, typename ChannelState, typename Dsp>
class SimpleRealtimeEffect : public EffectWithSettings<Settings, PerTrackEffect>
{
    using Base = EffectWithSettings<Settings, PerTrackEffect>;

public:
    ::EffectType GetType() const override { return EffectTypeProcess; }
    EffectDefinitionInterface::RealtimeSince RealtimeSupport() const override
    {
        return EffectDefinitionInterface::RealtimeSince::After_3_1;
    }

    struct Instance : public PerTrackEffect::Instance, public EffectInstanceWithBlockSize
    {
        explicit Instance(const PerTrackEffect& effect)
            : PerTrackEffect::Instance{effect} {}

        bool ProcessInitialize(EffectSettings& settings, double sampleRate, ChannelNames) override
        {
            Dsp::init(mMaster, Base::GetSettings(settings), sampleRate);
            attachMonitor(mMaster);
            return true;
        }

        size_t ProcessBlock(EffectSettings& settings, const float* const* inBlock, float* const* outBlock,
                            size_t blockLen) override
        {
            Dsp::process(mMaster, Base::GetSettings(settings), inBlock[0], outBlock[0], blockLen);
            return blockLen;
        }

        bool RealtimeInitialize(EffectSettings&, double, size_t) override
        {
            SetBlockSize(512);
            mSlaves.clear();
            return true;
        }

        bool RealtimeAddProcessor(EffectSettings& settings, EffectOutputs*, unsigned, float sampleRate) override
        {
            ChannelState state;
            Dsp::init(state, Base::GetSettings(settings), sampleRate);
            attachMonitor(state);
            mSlaves.push_back(std::move(state));
            return true;
        }

        bool RealtimeFinalize(EffectSettings&) noexcept override
        {
            mSlaves.clear();
            return true;
        }

        bool RealtimeSuspend() override
        {
            for (ChannelState& s : mSlaves) {
                Dsp::reset(s);
            }
            return true;
        }

        size_t RealtimeProcess(size_t group, EffectSettings& settings, const float* const* inbuf,
                               float* const* outbuf, size_t numSamples) override
        {
            if (group >= mSlaves.size()) {
                return 0;
            }
            Dsp::process(mSlaves[group], Base::GetSettings(settings), inbuf[0], outbuf[0], numSamples);
            return numSamples;
        }

        unsigned GetAudioInCount() const override { return 1; }
        unsigned GetAudioOutCount() const override { return 1; }

        const EffectMonitor& monitor() const { return mMonitor; }

        void attachMonitor(ChannelState& state)
        {
            if constexpr (detail::HasMonitor<ChannelState>::value) {
                state.monitor = &mMonitor;
            }
        }

        EffectMonitor mMonitor;
        ChannelState mMaster;
        std::vector<ChannelState> mSlaves;
    };

    std::shared_ptr<::EffectInstance> MakeInstance() const override
    {
        return std::make_shared<Instance>(*this);
    }
};
}
