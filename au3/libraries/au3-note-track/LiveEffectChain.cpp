/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: the highlighted MIDI track's realtime effects, for the live keyboard stream.
 */
#include "LiveEffectChain.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "au3-components/EffectInterface.h"
#include "au3-realtime-effects/RealtimeEffectState.h"

using namespace notetracksynth;

namespace {
constexpr unsigned kChannels = 2;
constexpr unsigned kMaxPorts = 16;   // effects with more inputs/outputs than this are left out
}

struct LiveEffectChain::Stage {
    std::shared_ptr<EffectInstance> instance;
    std::weak_ptr<RealtimeEffectState> source;
    unsigned numIn = 0;
    unsigned numOut = 0;
    size_t blockSize = 512;
    float amount = 1.0f;   // daw/main: < 1 mixes the output back towards the input (offline chains)

    // Settings hand-over without locks: the main thread fills `pending`; the audio thread moves it to
    // `active` and leaves the previous one in `garbage`, which the main thread frees later.
    std::unique_ptr<EffectSettings> active;              // audio thread (main thread before start)
    std::atomic<EffectSettings*> pending { nullptr };
    std::atomic<EffectSettings*> garbage { nullptr };

    ~Stage()
    {
        delete pending.exchange(nullptr);
        delete garbage.exchange(nullptr);
    }

    //! Same channel layout as RealtimeEffectState (AllocateChannelsToProcessors) for 2 channels
    template<typename F>
    void ForEachProcessor(const F& f) const
    {
        unsigned in = 0;
        size_t processor = 0;
        for (unsigned out = 0; out < kChannels; out += std::max(1u, numOut)) {
            f(processor++, in, out);
            in = (in + numIn) % kChannels;
        }
    }
};

LiveEffectChain::LiveEffectChain(double sampleRate, size_t maxFrames)
    : mRate(sampleRate), mMaxFrames(std::max<size_t>(64, maxFrames)), mBuffers(5 * mMaxFrames, 0.0f)
{
}

bool LiveEffectChain::AddStage(const std::shared_ptr<RealtimeEffectState>& state, const EffectSettings& settings, float amount)
{
    const EffectInstanceFactory* factory = state->GetEffect();
    if (!factory) {
        return false;
    }
    auto instance = factory->MakeInstance();
    if (!instance) {
        return false;
    }
    auto stage = std::make_unique<Stage>();
    stage->source = state;
    stage->amount = std::clamp(amount, 0.0f, 1.0f);
    stage->active = std::make_unique<EffectSettings>(settings);
    stage->numIn = instance->GetAudioInCount();
    stage->numOut = instance->GetAudioOutCount();
    if (stage->numIn == 0 || stage->numOut == 0 || stage->numIn > kMaxPorts || stage->numOut > kMaxPorts) {
        return false;
    }
    instance->SetBlockSize(512);
    if (!instance->RealtimeInitialize(*stage->active, mRate, mMaxFrames)) {
        return false;
    }
    bool ok = true;
    stage->instance = instance;
    stage->ForEachProcessor([&](size_t, unsigned, unsigned) {
        ok = ok && instance->RealtimeAddProcessor(*stage->active, nullptr, stage->numIn, static_cast<float>(mRate));
    });
    if (!ok) {
        instance->RealtimeFinalize(*stage->active);
        return false;
    }
    stage->blockSize = std::max<size_t>(1, instance->GetBlockSize());
    mStages.push_back(std::move(stage));
    return true;
}

std::shared_ptr<LiveEffectChain> LiveEffectChain::Build(const std::vector<std::shared_ptr<RealtimeEffectState> >& states,
                                                        double sampleRate, size_t maxFrames)
{
    std::shared_ptr<LiveEffectChain> chain(new LiveEffectChain(sampleRate, maxFrames));
    for (const auto& state : states) {
        chain->mSources.push_back(state);
        if (!state || state->IsCurveDriven()) {
            continue;
        }
        auto access = state->GetAccess();
        if (!access) {
            continue;
        }
        chain->AddStage(state, access->Get(), 1.0f);
    }
    // With no stages it is still useful to callers comparing Sources(); Process passes the sound through
    return chain;
}

std::shared_ptr<LiveEffectChain> LiveEffectChain::BuildOffline(const std::vector<std::shared_ptr<RealtimeEffectState> >& states,
                                                               const std::vector<float>& amounts, double sampleRate,
                                                               size_t maxFrames)
{
    std::shared_ptr<LiveEffectChain> chain(new LiveEffectChain(sampleRate, maxFrames));
    for (size_t i = 0; i < states.size(); ++i) {
        const auto& state = states[i];
        chain->mSources.push_back(state);
        const float amount = i < amounts.size() ? amounts[i] : 1.0f;
        if (!state || !(amount > 0.0f)) {
            continue;
        }
        const EffectSettings& settings = state->GetSettings();
        if (!settings.extra.GetActive()) {
            continue; // bypassed
        }
        chain->AddStage(state, settings, amount);
    }
    return chain;
}

LiveEffectChain::~LiveEffectChain()
{
    for (auto& stage : mStages) {
        if (stage->instance && stage->active) {
            stage->instance->RealtimeFinalize(*stage->active);
        }
    }
}

void LiveEffectChain::SyncSettings()
{
    for (auto& stage : mStages) {
        delete stage->garbage.exchange(nullptr);
        const auto state = stage->source.lock();
        if (!state) {
            continue;
        }
        const auto access = state->GetAccess();
        if (!access) {
            continue;
        }
        auto fresh = std::make_unique<EffectSettings>(access->Get());
        delete stage->pending.exchange(fresh.release());
    }
}

void LiveEffectChain::Process(float* interleaved, size_t frames)
{
    if (mStages.empty()) {
        return;
    }
    float* const inL = mBuffers.data();
    float* const inR = inL + mMaxFrames;
    float* const outL = inR + mMaxFrames;
    float* const outR = outL + mMaxFrames;
    float* const dummy = outR + mMaxFrames;

    // Pick up new settings once per callback
    for (auto& stage : mStages) {
        if (stage->garbage.load(std::memory_order_acquire) == nullptr) {
            if (EffectSettings* fresh = stage->pending.exchange(nullptr, std::memory_order_acq_rel)) {
                stage->garbage.store(stage->active.release(), std::memory_order_release);
                stage->active.reset(fresh);
            }
        }
    }

    for (size_t done = 0; done < frames;) {
        const size_t n = std::min(mMaxFrames, frames - done);
        float* const io = interleaved + done * kChannels;
        for (size_t i = 0; i < n; ++i) {
            inL[i] = io[2 * i];
            inR[i] = io[2 * i + 1];
        }
        std::array<float*, kChannels> in { inL, inR };
        std::array<float*, kChannels> out { outL, outR };

        for (auto& stage : mStages) {
            EffectSettings& settings = *stage->active;
            if (!settings.extra.GetActive()) {
                continue;   // bypassed
            }
            EffectInstance& instance = *stage->instance;
            EffectInstance::MessagePackage package { settings, nullptr };
            instance.RealtimeProcessStart(package);

            // Effects that write fewer outputs than channels leave the rest as they were
            std::copy_n(in[0], n, out[0]);
            std::copy_n(in[1], n, out[1]);
            stage->ForEachProcessor([&](size_t processor, unsigned inIndex, unsigned outIndex) {
                std::array<const float*, kMaxPorts> clientIn {};
                std::array<float*, kMaxPorts> clientOut {};
                for (unsigned k = 0; k < stage->numIn; ++k) {
                    clientIn[k] = in[(inIndex + k) % kChannels];
                }
                for (unsigned k = 0; k < stage->numOut; ++k) {
                    const unsigned ch = outIndex + k;
                    clientOut[k] = ch < kChannels ? out[ch] : dummy;
                }
                for (size_t block = 0; block < n; block += stage->blockSize) {
                    const size_t cnt = std::min(stage->blockSize, n - block);
                    std::array<const float*, kMaxPorts> bin {};
                    std::array<float*, kMaxPorts> bout {};
                    for (unsigned k = 0; k < stage->numIn; ++k) {
                        bin[k] = clientIn[k] + block;
                    }
                    for (unsigned k = 0; k < stage->numOut; ++k) {
                        // The dummy is shared by every block: always write it from its start
                        bout[k] = clientOut[k] == dummy ? dummy : clientOut[k] + block;
                    }
                    instance.RealtimeProcess(processor, settings, bin.data(), bout.data(), cnt);
                }
            });
            instance.RealtimeProcessEnd(settings);
            if (stage->amount < 1.0f) {
                const float a = stage->amount;
                for (unsigned c = 0; c < kChannels; ++c) {
                    for (size_t i = 0; i < n; ++i) {
                        out[c][i] = in[c][i] + a * (out[c][i] - in[c][i]);
                    }
                }
            }
            std::swap(in, out);
        }

        for (size_t i = 0; i < n; ++i) {
            io[2 * i] = in[0][i];
            io[2 * i + 1] = in[1][i];
        }
        done += n;
    }
}
