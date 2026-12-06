/*
* Audacity: A Digital Audio Editor
*
* daw/main: see NoteTrackSynth.h
*/
#include "NoteTrackSynth.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>

#include <fluidsynth.h>
#include <portaudio.h>

#include "au3-audio-devices/AudioIOBase.h"
#include "au3-audio-devices/DeviceManager.h"

#include "NoteTrack.h"
#include "MidiTrackSound.h"
#include "MidiLoopRegions.h"
#include "WrapAllegro.h"

namespace notetracksynth {
void RegisterVorbisDecoder(); // DawVorbisDecoder.cpp

struct SynthInstance {
    fluid_settings_t* settings = nullptr;
    fluid_synth_t* synth = nullptr;
    int sfId = -1;
    std::string path;
    double rate = 0.0;

    ~SynthInstance()
    {
        if (synth) {
            delete_fluid_synth(synth);
        }
        if (settings) {
            delete_fluid_settings(settings);
        }
    }
};
}

using namespace notetracksynth;

namespace {
constexpr double RELEASE_TAIL_SECONDS = 2.0; // let the last notes ring out
constexpr size_t MAX_IDLE_INSTANCES = 8;
constexpr size_t INITIAL_RENDER_FRAMES = 1 << 16;

//! Synths are expensive to create (the SoundFont is parsed), so idle ones are kept and reused.
//! Main thread only. FluidSynth's sample cache shares sample data between synths of one file.
std::vector<std::shared_ptr<SynthInstance> >& Pool()
{
    static std::vector<std::shared_ptr<SynthInstance> > pool;
    return pool;
}

std::shared_ptr<SynthInstance> MakeInstance(const std::string& path, double rate)
{
    RegisterVorbisDecoder();

    auto instance = std::make_shared<SynthInstance>();
    instance->path = path;
    instance->rate = rate;
    instance->settings = new_fluid_settings();
    if (!instance->settings) {
        return {};
    }
    fluid_settings_setnum(instance->settings, "synth.sample-rate", rate);
    fluid_settings_setnum(instance->settings, "synth.gain", 0.6);
    fluid_settings_setint(instance->settings, "synth.polyphony", 256);
    fluid_settings_setint(instance->settings, "synth.reverb.active", 1);
    fluid_settings_setint(instance->settings, "synth.chorus.active", 1);

    instance->synth = new_fluid_synth(instance->settings);
    if (!instance->synth) {
        return {};
    }
    instance->sfId = fluid_synth_sfload(instance->synth, path.c_str(), 1);
    if (instance->sfId == FLUID_FAILED) {
        return {};
    }
    return instance;
}

//! An idle synth for this SoundFont and rate, or a new one
std::shared_ptr<SynthInstance> Acquire(const std::string& path, double rate)
{
    auto& pool = Pool();
    for (const auto& instance : pool) {
        if (instance.use_count() == 1 && instance->path == path && instance->rate == rate) {
            fluid_synth_system_reset(instance->synth);
            // Let reverb and chorus die out, so the last play's tail isn't heard at the next start
            static std::vector<float> scratch(4096);
            for (int frames = static_cast<int>(rate * 2); frames > 0; frames -= 4096) {
                fluid_synth_write_float(instance->synth, std::min(frames, 4096), scratch.data(), 0, 1, scratch.data(), 0, 1);
            }
            return instance;
        }
    }

    auto instance = MakeInstance(path, rate);
    if (!instance) {
        return {};
    }
    pool.push_back(instance);

    // Forget surplus idle synths (oldest first); in-use ones stay with their sequences
    size_t idle = std::count_if(pool.begin(), pool.end(), [](const auto& i) { return i.use_count() == 1; });
    for (auto it = pool.begin(); it != pool.end() && idle > MAX_IDLE_INSTANCES;) {
        if (it->use_count() == 1 && *it != instance) {
            it = pool.erase(it);
            --idle;
        } else {
            ++it;
        }
    }
    return instance;
}

constexpr double DEFAULT_PRELOAD_RATE = 44100.0;
}

bool notetracksynth::PreloadSoundFont(const std::string& path)
{
    if (path.empty()) {
        return false;
    }
    for (const auto& instance : Pool()) {
        if (instance->path == path) {
            return true;
        }
    }
    return static_cast<bool>(Acquire(path, DEFAULT_PRELOAD_RATE));
}

std::vector<SoundFontPreset> notetracksynth::ListPresets(const std::string& path)
{
    std::vector<SoundFontPreset> result;
    std::shared_ptr<SynthInstance> instance;
    for (const auto& i : Pool()) {
        if (i->path == path) {
            instance = i;
            break;
        }
    }
    if (!instance) {
        instance = Acquire(path, DEFAULT_PRELOAD_RATE);
    }
    if (!instance) {
        return result;
    }

    fluid_sfont_t* sfont = fluid_synth_get_sfont_by_id(instance->synth, instance->sfId);
    if (!sfont) {
        return result;
    }
    fluid_sfont_iteration_start(sfont);
    while (fluid_preset_t* preset = fluid_sfont_iteration_next(sfont)) {
        const char* name = fluid_preset_get_name(preset);
        result.push_back({ fluid_preset_get_banknum(preset), fluid_preset_get_num(preset), name ? name : "" });
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.bank != b.bank ? a.bank < b.bank : a.program < b.program;
    });
    return result;
}

// ---------------------------------------------------------------------------

std::shared_ptr<NoteTrackSynthSequence> NoteTrackSynthSequence::Create(const NoteTrack& track, const std::string& soundFontPath,
                                                                       double rate, bool silentIfUnavailable)
{
    if (!(rate > 0.0)) {
        return {};
    }
    auto synth = soundFontPath.empty() ? std::shared_ptr<SynthInstance> {} : Acquire(soundFontPath, rate);
    if (!synth && !silentIfUnavailable) {
        return {};
    }

    std::shared_ptr<NoteTrackSynthSequence> result(
        new NoteTrackSynthSequence(track.SharedPointer<const NoteTrack>(), synth, rate));

    // Copy the notes (main thread): the audio thread must not touch the Allegro sequence
    const double origin = track.GetStartTime();
    Alg_seq& seq = track.GetSeq();
    seq.convert_to_seconds();
    Alg_iterator iter(&seq, false);
    iter.begin();
    double lastEnd = origin;
    while (Alg_event_ptr event = iter.next()) {
        if (!event->is_note()) {
            continue;
        }
        auto* note = static_cast<Alg_note_ptr>(event);
        const double start = origin + note->time;
        const double end = start + std::max(0.01, note->dur);
        const auto pitch = static_cast<uint8_t>(std::clamp(static_cast<int>(note->pitch + 0.5), 0, 127));
        const auto velocity = static_cast<uint8_t>(std::clamp(static_cast<int>(note->loud + 0.5), 1, 127));
        const Note n { static_cast<int64_t>(start * rate + 0.5), static_cast<int64_t>(end * rate + 0.5), pitch, velocity };
        result->mNotes.push_back(n);
        result->mEvents.push_back({ n.start, 1, pitch, velocity });
        result->mEvents.push_back({ n.end, 0, pitch, 0 });
        lastEnd = std::max(lastEnd, end);
    }
    iter.end();

    // daw/main: a track without notes still plays (silence), so a MIDI-only take on an empty
    // MIDI track has a playback stream to run on

    // Note-offs before note-ons at the same sample, so repeated notes retrigger
    std::stable_sort(result->mEvents.begin(), result->mEvents.end(), [](const Event& a, const Event& b) {
        return a.sample != b.sample ? a.sample < b.sample : a.on < b.on;
    });

    result->mStartTime = origin;
    result->mEndTime = lastEnd + RELEASE_TAIL_SECONDS;

    // The track's instrument (changes while playing are picked up in Render)
    const MidiTrackSound& sound = MidiTrackSound::Get(track);
    result->ApplyInstrument(sound.bank, sound.program);

    // Loop box fades
    auto toSpline = [](const std::vector<double>& points) {
        FadeSpline spline;
        spline.count = static_cast<int>(std::min<size_t>(points.size(), FadeSpline::maxPoints));
        for (int i = 0; i < spline.count; ++i) {
            spline.y[i] = static_cast<float>(points[i]);
        }
        return spline;
    };
    for (const auto& r : MidiLoopRegions::Get(track).regions) {
        if (r.fadeIn > 0.0) {
            result->mFades.push_back({ static_cast<int64_t>(r.start * rate + 0.5), std::max<int64_t>(1, static_cast<int64_t>(r.fadeIn * rate)),
                                       true, toSpline(r.fadeInCurve) });
        }
        if (r.fadeOut > 0.0) {
            const int64_t len = std::max<int64_t>(1, static_cast<int64_t>(r.fadeOut * rate));
            result->mFades.push_back({ static_cast<int64_t>(r.end * rate + 0.5) - len, len, false, toSpline(r.fadeOutCurve) });
        }
    }

    result->mLeft.resize(INITIAL_RENDER_FRAMES);
    result->mRight.resize(INITIAL_RENDER_FRAMES);
    return result;
}

NoteTrackSynthSequence::NoteTrackSynthSequence(std::shared_ptr<const NoteTrack> track, std::shared_ptr<SynthInstance> synth, double rate)
    : mTrack(std::move(track)), mSynth(std::move(synth)), mRate(rate)
{
}

NoteTrackSynthSequence::~NoteTrackSynthSequence() = default;

double NoteTrackSynthSequence::GetStartTime() const
{
    return mStartTime;
}

double NoteTrackSynthSequence::GetEndTime() const
{
    return mEndTime;
}

sampleFormat NoteTrackSynthSequence::WidestEffectiveFormat() const
{
    return floatSample;
}

void NoteTrackSynthSequence::GetEnvelopeValues(double* buffer, size_t bufferLen, double, bool) const
{
    std::fill(buffer, buffer + bufferLen, 1.0);
}

const ChannelGroup* NoteTrackSynthSequence::FindChannelGroup() const
{
    return mTrack.get();
}

float NoteTrackSynthSequence::GetChannelVolume(int channel) const
{
    const MidiTrackSound& sound = MidiTrackSound::Get(*mTrack);
    const float volume = sound.volume.load(std::memory_order_relaxed);
    const float pan = sound.pan.load(std::memory_order_relaxed);
    // Same pan law as wave tracks: the far side is turned down
    const float side = channel == 0 ? (pan > 0.0f ? 1.0f - pan : 1.0f) : (pan < 0.0f ? 1.0f + pan : 1.0f);
    return volume * side;
}

void NoteTrackSynthSequence::ApplyInstrument(int bank, int program) const
{
    if (!mSynth || (bank == mBank && program == mProgram)) {
        return;
    }
    fluid_synth_t* fs = mSynth->synth;
    const int channel = bank == 128 ? 9 : 0;
    if (channel != mChannel) {
        fluid_synth_all_notes_off(fs, mChannel);
    }
    mChannel = channel;
    if (fluid_synth_program_select(fs, mChannel, mSynth->sfId, bank, program) != FLUID_OK) {
        fluid_synth_program_select(fs, mChannel, mSynth->sfId, bank == 128 ? 128 : 0, 0);
    }
    mBank = bank;
    mProgram = program;
}

void NoteTrackSynthSequence::ApplyFades(int64_t start, size_t len) const
{
    const int64_t end = start + static_cast<int64_t>(len);
    for (const Fade& f : mFades) {
        const int64_t a = std::max(start, f.start);
        const int64_t b = std::min(end, f.start + f.length);
        for (int64_t i = a; i < b; ++i) {
            double t = static_cast<double>(i - f.start) / f.length; // 0..1 through the fade
            if (!f.fadeIn) {
                t = 1.0 - t;
            }
            const float g = static_cast<float>(f.curve.evaluate(t));
            mLeft[static_cast<size_t>(i - start)] *= g;
            mRight[static_cast<size_t>(i - start)] *= g;
        }
    }
}

bool NoteTrackSynthSequence::GetSolo() const
{
    return mTrack->GetSolo();
}

bool NoteTrackSynthSequence::GetMute() const
{
    return mTrack->GetMute();
}

AudioGraph::ChannelType NoteTrackSynthSequence::GetChannelType() const
{
    return AudioGraph::LeftChannel; // first channel of a stereo pair, like a stereo wave track
}

void NoteTrackSynthSequence::Seek(int64_t sample) const
{
    if (!mSynth) {
        mNextSample = sample;
        return;
    }
    fluid_synth_t* fs = mSynth->synth;
    fluid_synth_all_sounds_off(fs, -1);

    mCursor = std::lower_bound(mEvents.begin(), mEvents.end(), sample,
                               [](const Event& e, int64_t s) { return e.sample < s; }) - mEvents.begin();
    // Notes already sounding at the new position start from here
    for (const Note& note : mNotes) {
        if (note.start < sample && sample < note.end) {
            fluid_synth_noteon(fs, mChannel, note.pitch, note.velocity);
        }
    }
    mNextSample = sample;
}

void NoteTrackSynthSequence::Render(int64_t start, size_t len) const
{
    if (start == mCacheStart && len <= mCacheLen) {
        return; // another channel of the block just rendered
    }
    if (start != mNextSample) {
        Seek(start);
    }
    // An instrument change while playing is heard right away
    {
        const MidiTrackSound& sound = MidiTrackSound::Get(*mTrack);
        ApplyInstrument(sound.bank.load(std::memory_order_relaxed), sound.program.load(std::memory_order_relaxed));
    }
    if (mLeft.size() < len) {
        mLeft.resize(len);
        mRight.resize(len);
    }
    if (!mSynth) {
        // No SoundFont: silence
        std::fill(mLeft.begin(), mLeft.begin() + static_cast<std::ptrdiff_t>(len), 0.0f);
        std::fill(mRight.begin(), mRight.begin() + static_cast<std::ptrdiff_t>(len), 0.0f);
        mCacheStart = start;
        mCacheLen = len;
        mNextSample = start + static_cast<int64_t>(len);
        return;
    }

    fluid_synth_t* fs = mSynth->synth;
    const int64_t end = start + static_cast<int64_t>(len);
    size_t pos = 0;
    while (pos < len) {
        const int64_t now = start + static_cast<int64_t>(pos);
        size_t chunk = len - pos;
        if (mCursor < mEvents.size() && mEvents[mCursor].sample < end) {
            chunk = static_cast<size_t>(std::max<int64_t>(0, mEvents[mCursor].sample - now));
        }
        if (chunk > 0) {
            fluid_synth_write_float(fs, static_cast<int>(chunk), mLeft.data(), static_cast<int>(pos), 1,
                                    mRight.data(), static_cast<int>(pos), 1);
            pos += chunk;
        }
        // Apply every event that is due now
        const int64_t due = start + static_cast<int64_t>(pos);
        while (mCursor < mEvents.size() && mEvents[mCursor].sample <= due && mEvents[mCursor].sample < end) {
            const Event& e = mEvents[mCursor++];
            if (e.on) {
                fluid_synth_noteon(fs, mChannel, e.pitch, e.velocity);
            } else {
                fluid_synth_noteoff(fs, mChannel, e.pitch);
            }
        }
    }

    ApplyFades(start, len);

    mCacheStart = start;
    mCacheLen = len;
    mNextSample = end;
}

bool NoteTrackSynthSequence::DoGet(size_t iChannel, size_t nBuffers, const samplePtr buffers[], sampleFormat format,
                                   sampleCount start, size_t len, bool backwards, fillFormat, bool,
                                   sampleCount* pNumWithinClips) const
{
    if (backwards || format != floatSample) {
        // Reverse play (scrubbing) isn't supported: silence
        for (size_t b = 0; b < nBuffers; ++b) {
            std::memset(buffers[b], 0, len * SAMPLE_SIZE(format));
        }
        if (pNumWithinClips) {
            *pNumWithinClips = 0;
        }
        return true;
    }

    Render(start.as_long_long(), len);
    for (size_t b = 0; b < nBuffers; ++b) {
        const float* src = (iChannel + b) == 0 ? mLeft.data() : mRight.data();
        std::memcpy(buffers[b], src, len * sizeof(float));
    }
    if (pNumWithinClips) {
        *pNumWithinClips = len;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Live monitoring

namespace {
struct LiveEvent {
    enum Type : uint8_t {
        NoteOn, NoteOff, Control, Bend, Program, AllOff
    };
    Type type;
    uint8_t a;
    uint8_t b;
    int16_t value;
};

//! Single producer (main thread), single consumer (audio callback)
class LiveEventQueue
{
public:
    bool Push(const LiveEvent& e)
    {
        const size_t head = mHead.load(std::memory_order_relaxed);
        const size_t next = (head + 1) % mEvents.size();
        if (next == mTail.load(std::memory_order_acquire)) {
            return false; // full: drop
        }
        mEvents[head] = e;
        mHead.store(next, std::memory_order_release);
        return true;
    }

    bool Pop(LiveEvent& e)
    {
        const size_t tail = mTail.load(std::memory_order_relaxed);
        if (tail == mHead.load(std::memory_order_acquire)) {
            return false;
        }
        e = mEvents[tail];
        mTail.store((tail + 1) % mEvents.size(), std::memory_order_release);
        return true;
    }

private:
    std::array<LiveEvent, 2048> mEvents {};
    std::atomic<size_t> mHead { 0 };
    std::atomic<size_t> mTail { 0 };
};

//! The playback device chosen in audio setup, the same way AudioIOBase::getPlayDevIndex picks it
PaDeviceIndex PlaybackDeviceIndex()
{
    const std::string host = AudioIOHost.Read().ToStdString(wxConvUTF8);
    const std::string device = AudioIOPlaybackDevice.Read().ToStdString(wxConvUTF8);
    DeviceManager* dm = DeviceManager::Instance();
    if (!device.empty()) {
        const int index = dm->GetOutputDevicePaIndex(host, device);
        if (index >= 0) {
            return index;
        }
    }
    if (const DeviceSourceMap* def = dm->GetDefaultOutputDevice(dm->GetHostIndex(host))) {
        return def->deviceIndex;
    }
    const PaDeviceIndex index = Pa_GetDefaultOutputDevice();
    return index < 0 ? 0 : index;
}
}

namespace notetracksynth {
struct LiveSynth::Impl {
    bool paInitialized = false;
    PaStream* stream = nullptr;
    double rate = 0.0;
    PaDeviceIndex device = paNoDevice;

    std::shared_ptr<SynthInstance> synth;               // owned by the main thread
    std::atomic<SynthInstance*> current { nullptr };   // what the callback renders
    std::atomic<uint64_t> callbacks { 0 };             // counts callbacks, for safe retirement
    std::vector<std::pair<std::shared_ptr<SynthInstance>, uint64_t> > retired;

    LiveEventQueue queue;
    std::string path;
    int channel = 0;                                   // callback-side channel (9 for drum kits)
    int bank = 0;
    int program = 0;

    static int Callback(const void*, void* output, unsigned long frames, const PaStreamCallbackTimeInfo*, PaStreamCallbackFlags,
                        void* user)
    {
        auto* self = static_cast<Impl*>(user);
        auto* out = static_cast<float*>(output);
        SynthInstance* instance = self->current.load(std::memory_order_acquire);
        if (!instance) {
            std::fill(out, out + frames * 2, 0.0f);
            LiveEvent e;
            while (self->queue.Pop(e)) {
            }
        } else {
            fluid_synth_t* fs = instance->synth;
            LiveEvent e;
            while (self->queue.Pop(e)) {
                switch (e.type) {
                case LiveEvent::NoteOn: fluid_synth_noteon(fs, self->channel, e.a, e.b);
                    break;
                case LiveEvent::NoteOff: fluid_synth_noteoff(fs, self->channel, e.a);
                    break;
                case LiveEvent::Control: fluid_synth_cc(fs, self->channel, e.a, e.b);
                    break;
                case LiveEvent::Bend: fluid_synth_pitch_bend(fs, self->channel, e.value);
                    break;
                case LiveEvent::Program: {
                    fluid_synth_all_notes_off(fs, -1);
                    const int bank = e.value;
                    self->channel = bank == 128 ? 9 : 0;
                    if (fluid_synth_program_select(fs, self->channel, instance->sfId, bank, e.a) != FLUID_OK) {
                        fluid_synth_program_select(fs, self->channel, instance->sfId, bank == 128 ? 128 : 0, 0);
                    }
                    break;
                }
                case LiveEvent::AllOff: fluid_synth_all_notes_off(fs, -1);
                    break;
                }
            }
            fluid_synth_write_float(fs, static_cast<int>(frames), out, 0, 2, out, 1, 2);
        }
        self->callbacks.fetch_add(1, std::memory_order_release);
        return paContinue;
    }

    bool OpenStream()
    {
        const PaDeviceIndex wanted = PlaybackDeviceIndex();
        if (stream && wanted == device) {
            return true;
        }
        CloseStream();
        if (!paInitialized) {
            if (Pa_Initialize() != paNoError) {
                return false;
            }
            paInitialized = true;
        }
        const PaDeviceInfo* info = Pa_GetDeviceInfo(wanted);
        if (!info || info->maxOutputChannels < 2) {
            return false;
        }
        PaStreamParameters params {};
        params.device = wanted;
        params.channelCount = 2;
        params.sampleFormat = paFloat32;
        params.suggestedLatency = info->defaultLowOutputLatency;
        const double streamRate = info->defaultSampleRate > 0 ? info->defaultSampleRate : 48000.0;
        if (Pa_OpenStream(&stream, nullptr, &params, streamRate, paFramesPerBufferUnspecified, paClipOff, &Callback, this)
            != paNoError) {
            stream = nullptr;
            return false;
        }
        if (Pa_StartStream(stream) != paNoError) {
            Pa_CloseStream(stream);
            stream = nullptr;
            return false;
        }
        device = wanted;
        rate = streamRate;
        return true;
    }

    void CloseStream()
    {
        if (stream) {
            Pa_StopStream(stream); // waits for the callback to finish
            Pa_CloseStream(stream);
            stream = nullptr;
        }
        current.store(nullptr, std::memory_order_release);
        synth.reset();
        retired.clear();
        path.clear();
    }

    //! Free retired synths the callback has certainly stopped using
    void Collect()
    {
        const uint64_t now = callbacks.load(std::memory_order_acquire);
        retired.erase(std::remove_if(retired.begin(), retired.end(), [&](const auto& r) {
            return !stream || now >= r.second + 2;
        }), retired.end());
    }
};

LiveSynth& LiveSynth::Get()
{
    static LiveSynth instance;
    return instance;
}

LiveSynth::LiveSynth()
    : mImpl(std::make_unique<Impl>())
{
}

LiveSynth::~LiveSynth()
{
    Shutdown();
}

bool LiveSynth::SetSound(const std::string& soundFontPath, int bank, int program)
{
    Impl& d = *mImpl;
    d.Collect();

    if (soundFontPath.empty()) {
        AllNotesOff();
        if (d.synth) {
            d.retired.emplace_back(d.synth, d.callbacks.load(std::memory_order_acquire));
            d.synth.reset();
        }
        d.current.store(nullptr, std::memory_order_release);
        d.path.clear();
        return true;
    }

    const PaDeviceIndex before = d.device;
    if (!d.OpenStream()) {
        return false;
    }
    const bool streamChanged = d.device != before;

    if (soundFontPath != d.path || !d.synth || streamChanged) {
        auto instance = MakeInstance(soundFontPath, d.rate);
        if (!instance) {
            return false;
        }
        if (d.synth) {
            d.retired.emplace_back(d.synth, d.callbacks.load(std::memory_order_acquire));
        }
        d.synth = instance;
        d.path = soundFontPath;
        d.bank = -1;
        d.current.store(instance.get(), std::memory_order_release);
    }

    if (bank != d.bank || program != d.program) {
        d.bank = bank;
        d.program = program;
        d.queue.Push({ LiveEvent::Program, static_cast<uint8_t>(std::clamp(program, 0, 127)), 0, static_cast<int16_t>(bank) });
    }
    return true;
}

bool LiveSynth::IsActive() const
{
    return mImpl->current.load(std::memory_order_acquire) != nullptr;
}

void LiveSynth::NoteOn(int pitch, int velocity)
{
    if (IsActive()) {
        mImpl->queue.Push({ LiveEvent::NoteOn, static_cast<uint8_t>(std::clamp(pitch, 0, 127)),
                            static_cast<uint8_t>(std::clamp(velocity, 1, 127)), 0 });
    }
}

void LiveSynth::NoteOff(int pitch)
{
    if (IsActive()) {
        mImpl->queue.Push({ LiveEvent::NoteOff, static_cast<uint8_t>(std::clamp(pitch, 0, 127)), 0, 0 });
    }
}

void LiveSynth::ControlChange(int controller, int value)
{
    if (IsActive()) {
        mImpl->queue.Push({ LiveEvent::Control, static_cast<uint8_t>(std::clamp(controller, 0, 127)),
                            static_cast<uint8_t>(std::clamp(value, 0, 127)), 0 });
    }
}

void LiveSynth::PitchBend(int value14)
{
    if (IsActive()) {
        mImpl->queue.Push({ LiveEvent::Bend, 0, 0, static_cast<int16_t>(std::clamp(value14, 0, 16383)) });
    }
}

void LiveSynth::AllNotesOff()
{
    if (IsActive()) {
        mImpl->queue.Push({ LiveEvent::AllOff, 0, 0, 0 });
    }
}

void LiveSynth::Shutdown()
{
    if (!mImpl) {
        return;
    }
    mImpl->CloseStream();
    if (mImpl->paInitialized) {
        Pa_Terminate();
        mImpl->paInitialized = false;
    }
}
} // namespace notetracksynth
