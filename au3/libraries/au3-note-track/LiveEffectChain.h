/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: the highlighted MIDI track's realtime effects, for the live keyboard stream.
 */
#pragma once

#include <atomic>
#include <memory>
#include <vector>

class RealtimeEffectState;
class EffectInstance;
struct EffectSettings;

namespace notetracksynth {
//! Its own instances of a list of realtime effects (the track's stack, then the master stack), so
//! the live keyboard stream can run them while playback runs the originals on another thread.
//! Built and destroyed on the main thread; Process() runs in the live stream's callback and neither
//! allocates nor locks. Settings follow the originals through SyncSettings() (main thread).
class NOTE_TRACK_API LiveEffectChain
{
public:
    //! Effects that are curve-driven (their amount follows a clip/box curve) are left out: the live
    //! stream has no timeline position. Returns nullptr when nothing could be built.
    static std::shared_ptr<LiveEffectChain> Build(const std::vector<std::shared_ptr<RealtimeEffectState> >& states,
                                                  double sampleRate, size_t maxFrames = 1024);
    ~LiveEffectChain();

    LiveEffectChain(const LiveEffectChain&) = delete;
    LiveEffectChain& operator=(const LiveEffectChain&) = delete;

    //! Main thread: hand the originals' current settings (including bypass) to the audio thread
    void SyncSettings();
    //! Main thread: the states it was built from, in order
    const std::vector<std::weak_ptr<RealtimeEffectState> >& Sources() const { return mSources; }
    double SampleRate() const { return mRate; }

    //! Audio thread: processes interleaved stereo in place
    void Process(float* interleaved, size_t frames);

private:
    LiveEffectChain(double sampleRate, size_t maxFrames);
    struct Stage;

    double mRate = 0.0;
    size_t mMaxFrames = 0;
    std::vector<std::weak_ptr<RealtimeEffectState> > mSources;
    std::vector<std::unique_ptr<Stage> > mStages;
    std::vector<float> mBuffers;   // 5 planar channels: in L/R, out L/R, a dummy
};
}
