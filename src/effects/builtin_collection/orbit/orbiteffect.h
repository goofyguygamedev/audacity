/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include <array>
#include <vector>

#include "../common/simplerealtimeeffect.h"

namespace au::effects {
//! daw/main: moves the sound around the listener's head (best on headphones). Cues: panning, interaural
//! time difference, head shadow on the far ear, darker and quieter behind, brighter above / darker below.
struct OrbitSettings
{
    enum Motion {
        CircleClockwise = 0,
        CircleCounterClockwise,
        PingPong,           // left <-> right across the front
        FrontBack,
        UpDown,             // in front, rising above and dipping below
        OverHead,           // ear to ear in an arc over the top
        FigureEight,
        NumMotions
    };

    static constexpr int motionDefault = CircleClockwise;
    static constexpr double rateDefault = 0.25;     // cycles per second
    static constexpr double depthDefault = 100.0;   // %
    static constexpr double realismDefault = 70.0;  // % of the 3D cues (0 = plain panning)
    static constexpr double startDefault = 0.0;     // degrees into the cycle
    static constexpr double mixDefault = 100.0;     // %

    int mMotion { motionDefault };
    double mRate { rateDefault };
    double mDepth { depthDefault };
    double mRealism { realismDefault };
    double mStart { startDefault };
    double mMix { mixDefault };
};

bool operator==(const OrbitSettings& a, const OrbitSettings& b);
inline bool operator!=(const OrbitSettings& a, const OrbitSettings& b) { return !(a == b); }

//! Where the sound is: x = right (+) / left (-), y = front (+) / back (-), z = up (+) / down (-). Unit sphere.
struct OrbitPosition
{
    double x = 0.0;
    double y = 1.0;
    double z = 0.0;
};

class OrbitProcessor
{
public:
    static OrbitPosition position(int motion, double phase, double depth);

    void init(double sampleRate, unsigned numChannels);
    void reset();
    void process(const OrbitSettings& settings, const float* const* in, float* const* out, size_t n);

    double phase() const { return m_phase; }
    const OrbitPosition& lastPosition() const { return m_pos; }

    EffectMonitor* monitor = nullptr;

private:
    static constexpr size_t kDelaySize = 256;   // > 0.7 ms at 192 kHz

    void updateCues(const OrbitSettings& settings);

    double m_sampleRate = 44100.0;
    unsigned m_numChannels = 2;
    double m_phase = 0.0;
    bool m_started = false;
    OrbitPosition m_pos;

    std::array<float, kDelaySize> m_delayL {};   // the (mono) source; both ears read it
    size_t m_writePos = 0;

    // Cues, refreshed every few samples.
    float m_gainL = 1.0f, m_gainR = 1.0f;
    float m_delaySamplesL = 0.0f, m_delaySamplesR = 0.0f;     // target ITD per ear
    float m_curDelayL = 0.0f, m_curDelayR = 0.0f;             // smoothed
    float m_shadowCoefL = 1.0f, m_shadowCoefR = 1.0f;         // one-pole low-pass coefficients
    float m_tiltHigh = 1.0f;                                   // high-band gain (height)
    float m_tiltCoef = 0.1f;
    unsigned m_countdown = 0;

    float m_lpL = 0.0f, m_lpR = 0.0f;           // head shadow / rear darkening
    float m_tiltLowL = 0.0f, m_tiltLowR = 0.0f; // height tilt split
};

class OrbitEffect : public EffectWithSettings<OrbitSettings, PerTrackEffect>
{
public:
    static const ComponentInterfaceSymbol Symbol;

    OrbitEffect();

    ComponentInterfaceSymbol GetSymbol() const override;
    ::TranslatableString GetDescription() const override;
    ManualPageID ManualPage() const override;
    ::EffectType GetType() const override { return EffectTypeProcess; }
    EffectGroup GetGroup() const override { return EffectGroup::DistortionAndModulation; }
    RealtimeSince RealtimeSupport() const override { return RealtimeSince::After_3_1; }
    RegistryPaths GetFactoryPresets() const override;
    OptionalMessage LoadFactoryPreset(int id, EffectSettings& settings) const override;

    const EffectParameterMethods& Parameters() const override;

    struct Instance : public PerTrackEffect::Instance, public EffectInstanceWithBlockSize
    {
        explicit Instance(const PerTrackEffect& effect)
            : PerTrackEffect::Instance{effect} {}

        bool ProcessInitialize(EffectSettings& settings, double sampleRate, ChannelNames chanMap) override;
        size_t ProcessBlock(EffectSettings& settings, const float* const* inBlock, float* const* outBlock,
                            size_t blockLen) override;

        bool RealtimeInitialize(EffectSettings& settings, double sampleRate, size_t audioThreadBufferSize) override;
        bool RealtimeAddProcessor(EffectSettings& settings, EffectOutputs*, unsigned numChannels, float sampleRate) override;
        bool RealtimeFinalize(EffectSettings& settings) noexcept override;
        bool RealtimeSuspend() override;
        size_t RealtimeProcess(size_t group, EffectSettings& settings, const float* const* inbuf, float* const* outbuf,
                               size_t numSamples) override;

        unsigned GetAudioInCount() const override { return 2; }
        unsigned GetAudioOutCount() const override { return 2; }

        const EffectMonitor& monitor() const { return mMonitor; }

        EffectMonitor mMonitor;
        OrbitProcessor mMaster;
        std::vector<OrbitProcessor> mSlaves;
    };

    std::shared_ptr<::EffectInstance> MakeInstance() const override;

    using S = OrbitSettings;
    static constexpr EffectParameter Motion { &S::mMotion, L"Motion", S::motionDefault, 0, S::NumMotions - 1, 1 };
    static constexpr EffectParameter Rate { &S::mRate, L"Rate", S::rateDefault, 0.02, 10.0, 1 };
    static constexpr EffectParameter Depth { &S::mDepth, L"Depth", S::depthDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Realism { &S::mRealism, L"Realism", S::realismDefault, 0.0, 100.0, 1 };
    static constexpr EffectParameter Start { &S::mStart, L"Start", S::startDefault, 0.0, 360.0, 1 };
    static constexpr EffectParameter Mix { &S::mMix, L"Mix", S::mixDefault, 0.0, 100.0, 1 };
};
}
