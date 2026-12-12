/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include <utility>
#include <vector>

#include "simplerealtimeeffect.h"

namespace au::effects {
//! daw/main: like SimpleRealtimeEffect, but one state processes both channels of a track together
//! (2 in / 2 out), so effects can treat left and right differently (LFO phase spread, panning).
//! `Dsp` provides:
//!   static void init(State&, const Settings&, double sampleRate, unsigned channels); // main thread, may allocate
//!   static void reset(State&);                                                       // audio thread
//!   static void process(State&, const Settings&, const float* const* in, float* const* out, size_t n);
//! With channels == 1 (a mono track) only in[0]/out[0] may be touched.
template<typename Settings, typename State, typename Dsp>
class StereoRealtimeEffect : public EffectWithSettings<Settings, PerTrackEffect>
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

        bool ProcessInitialize(EffectSettings& settings, double sampleRate, ChannelNames chanMap) override
        {
            const bool stereo = chanMap && chanMap[0] != ChannelNameEOL && chanMap[1] == ChannelNameFrontRight;
            Dsp::init(mMaster, Base::GetSettings(settings), sampleRate, stereo ? 2 : 1);
            attachMonitor(mMaster);
            return true;
        }

        size_t ProcessBlock(EffectSettings& settings, const float* const* inBlock, float* const* outBlock,
                            size_t blockLen) override
        {
            Dsp::process(mMaster, Base::GetSettings(settings), inBlock, outBlock, blockLen);
            return blockLen;
        }

        bool RealtimeInitialize(EffectSettings&, double, size_t) override
        {
            SetBlockSize(512);
            mSlaves.clear();
            return true;
        }

        bool RealtimeAddProcessor(EffectSettings& settings, EffectOutputs*, unsigned numChannels, float sampleRate) override
        {
            State state;
            Dsp::init(state, Base::GetSettings(settings), sampleRate, numChannels >= 2 ? 2 : 1);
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
            for (State& s : mSlaves) {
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
            Dsp::process(mSlaves[group], Base::GetSettings(settings), inbuf, outbuf, numSamples);
            return numSamples;
        }

        unsigned GetAudioInCount() const override { return 2; }
        unsigned GetAudioOutCount() const override { return 2; }

        const EffectMonitor& monitor() const { return mMonitor; }

        void attachMonitor(State& state)
        {
            if constexpr (detail::HasMonitor<State>::value) {
                state.monitor = &mMonitor;
            }
        }

        EffectMonitor mMonitor;
        State mMaster;
        std::vector<State> mSlaves;
    };

    std::shared_ptr<::EffectInstance> MakeInstance() const override
    {
        return std::make_shared<Instance>(*this);
    }
};
}
