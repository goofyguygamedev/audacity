/*
* Audacity: A Digital Audio Editor
*
* daw/main: see NoteTrackSynth.h
*/
#include "NoteTrackSynth.h"
#include "LiveEffectChain.h" // daw/main

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>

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

// ---- daw/main: OfflineNoteRenderer (game music export: baked effects)

std::unique_ptr<OfflineNoteRenderer> OfflineNoteRenderer::Create(const std::string& soundFontPath, double rate)
{
    if (soundFontPath.empty() || !(rate > 0.0)) {
        return {};
    }
    auto synth = MakeInstance(soundFontPath, rate);
    if (!synth) {
        return {};
    }
    return std::unique_ptr<OfflineNoteRenderer>(new OfflineNoteRenderer(std::move(synth), rate));
}

OfflineNoteRenderer::OfflineNoteRenderer(std::shared_ptr<SynthInstance> synth, double rate)
    : mSynth(std::move(synth)), mRate(rate)
{
}

OfflineNoteRenderer::~OfflineNoteRenderer() = default;

void OfflineNoteRenderer::SetInstrument(int bank, int program)
{
    fluid_synth_t* fs = mSynth->synth;
    const int channel = bank == 128 ? 9 : 0;
    if (channel != mChannel) {
        fluid_synth_all_sounds_off(fs, mChannel);
    }
    mChannel = channel;
    if (fluid_synth_program_select(fs, mChannel, mSynth->sfId, bank, program) != FLUID_OK
        && fluid_synth_program_select(fs, mChannel, mSynth->sfId, bank == 128 ? 128 : 0, 0) != FLUID_OK) {
        fluid_synth_program_select(fs, mChannel, mSynth->sfId, 0, 0);
    }
}

void OfflineNoteRenderer::ControlChange(int controller, int value)
{
    fluid_synth_cc(mSynth->synth, mChannel, std::clamp(controller, 0, 127), std::clamp(value, 0, 127));
}

void OfflineNoteRenderer::NoteOn(int pitch, int velocity)
{
    fluid_synth_noteon(mSynth->synth, mChannel, std::clamp(pitch, 0, 127), std::clamp(velocity, 1, 127));
}

void OfflineNoteRenderer::NoteOff(int pitch)
{
    fluid_synth_noteoff(mSynth->synth, mChannel, std::clamp(pitch, 0, 127));
}

void OfflineNoteRenderer::Render(size_t frames, float* left, float* right)
{
    constexpr size_t chunk = 4096;
    for (size_t done = 0; done < frames;) {
        const int n = static_cast<int>(std::min(chunk, frames - done));
        fluid_synth_write_float(mSynth->synth, n, left + done, 0, 1, right + done, 0, 1);
        done += static_cast<size_t>(n);
    }
}

void OfflineNoteRenderer::Silence()
{
    fluid_synth_all_sounds_off(mSynth->synth, -1);
    constexpr size_t block = 4096;
    std::vector<float> l(block), r(block);
    const size_t maxBlocks = static_cast<size_t>(mRate * 10.0) / block + 1;
    for (size_t i = 0; i < maxBlocks; ++i) {
        Render(block, l.data(), r.data());
        float peak = 0.0f;
        for (size_t k = 0; k < block; ++k) {
            peak = std::max({ peak, std::abs(l[k]), std::abs(r[k]) });
        }
        if (peak < 1e-7f) {
            break;
        }
    }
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

void notetracksynth::ForgetSoundFont(const std::string& path)
{
    auto& pool = Pool();
    pool.erase(std::remove_if(pool.begin(), pool.end(), [&](const auto& i) { return i.use_count() == 1 && i->path == path; }),
               pool.end());
    // In-use synths of that file are left to their sequences, but must never be handed out again
    for (const auto& i : pool) {
        if (i->path == path) {
            i->path += " (stale)";
        }
    }
    LiveSynth::Get().ForgetSoundFont(path);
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

    // daw/main: a track without notes still plays (silence), so a MIDI-only take on an empty
    // MIDI track has a playback stream to run on
    result->mScore = MakeScore(track, rate);
    result->mStartTime = track.GetStartTime();
    result->mEndTime.store(result->mScore->endTime);

    // The track's instrument (changes while playing are picked up in Render)
    const MidiTrackSound& sound = MidiTrackSound::Get(track);
    result->ApplyInstrument(sound.bank, sound.program);

    result->mLeft.resize(INITIAL_RENDER_FRAMES);
    result->mRight.resize(INITIAL_RENDER_FRAMES);
    return result;
}

std::shared_ptr<const NoteTrackSynthSequence::Score> NoteTrackSynthSequence::MakeScore(const NoteTrack& track, double rate)
{
    auto score = std::make_shared<Score>();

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
        score->notes.push_back(n);
        score->events.push_back({ n.start, 1, pitch, velocity });
        score->events.push_back({ n.end, 0, pitch, 0 });
        lastEnd = std::max(lastEnd, end);
    }
    iter.end();

    // Note-offs before note-ons at the same sample, so repeated notes retrigger
    std::stable_sort(score->events.begin(), score->events.end(), [](const Event& a, const Event& b) {
        return a.sample != b.sample ? a.sample < b.sample : a.on < b.on;
    });
    score->endTime = lastEnd + RELEASE_TAIL_SECONDS;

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
            score->fades.push_back({ static_cast<int64_t>(r.start * rate + 0.5), std::max<int64_t>(1, static_cast<int64_t>(r.fadeIn * rate)),
                                     true, toSpline(r.fadeInCurve) });
        }
        if (r.fadeOut > 0.0) {
            const int64_t len = std::max<int64_t>(1, static_cast<int64_t>(r.fadeOut * rate));
            score->fades.push_back({ static_cast<int64_t>(r.end * rate + 0.5) - len, len, false, toSpline(r.fadeOutCurve) });
        }
    }
    return score;
}

NoteTrackSynthSequence::NoteTrackSynthSequence(std::shared_ptr<const NoteTrack> track, std::shared_ptr<SynthInstance> synth, double rate)
    : mTrack(std::move(track)), mTrackId(mTrack->GetId()), mSynth(std::move(synth)), mRate(rate)
{
}

NoteTrackSynthSequence::~NoteTrackSynthSequence() = default;

// ---- daw/main: live edits while playing

namespace {
//! Playback sequences that follow edits. Main thread only (the lock guards against tests and
//! exports that run elsewhere); entries die with their playback.
std::mutex gFollowingMutex;
std::vector<std::weak_ptr<NoteTrackSynthSequence>> gFollowing;
}

void NoteTrackSynthSequence::FollowEdits(const std::shared_ptr<NoteTrackSynthSequence>& sequence)
{
    if (!sequence) {
        return;
    }
    std::lock_guard lock(gFollowingMutex);
    gFollowing.erase(std::remove_if(gFollowing.begin(), gFollowing.end(), [](const auto& w) { return w.expired(); }),
                     gFollowing.end());
    gFollowing.push_back(sequence);
}

bool NoteTrackSynthSequence::HasLiveSequences()
{
    std::lock_guard lock(gFollowingMutex);
    return std::any_of(gFollowing.begin(), gFollowing.end(), [](const auto& w) { return !w.expired(); });
}

void NoteTrackSynthSequence::UpdateLiveNotes(const NoteTrack& track)
{
    std::vector<std::shared_ptr<NoteTrackSynthSequence>> targets;
    {
        std::lock_guard lock(gFollowingMutex);
        gFollowing.erase(std::remove_if(gFollowing.begin(), gFollowing.end(), [](const auto& w) { return w.expired(); }),
                         gFollowing.end());
        for (const auto& w : gFollowing) {
            if (auto seq = w.lock(); seq && seq->mTrackId == track.GetId()) {
                targets.push_back(std::move(seq));
            }
        }
    }
    for (const auto& seq : targets) {
        seq->Publish(MakeScore(track, seq->mRate));
    }
}

void NoteTrackSynthSequence::Publish(std::shared_ptr<const Score> score)
{
    std::shared_ptr<const Score> retired;
    std::shared_ptr<const Score> replaced;
    {
        std::lock_guard lock(mHandoffMutex);
        retired = std::move(mRetired);   // the score the audio thread let go of last time
        replaced = std::move(mPending);  // a newer edit came before the audio thread took this one
        mPending = score;
        mHasPending.store(true, std::memory_order_release);
    }
    mEndTime.store(score->endTime, std::memory_order_relaxed);
    // `retired` and `replaced` are freed here, on the main thread
}

void NoteTrackSynthSequence::AdoptPendingScore(int64_t start) const
{
    if (!mHasPending.load(std::memory_order_acquire)) {
        return;
    }
    std::unique_lock lock(mHandoffMutex, std::try_to_lock);
    if (!lock.owns_lock() || mRetired) {
        return; // the main thread is publishing, or hasn't freed the last one yet: next block
    }
    mRetired = std::move(mScore);
    mScore = std::move(mPending);
    mHasPending.store(false, std::memory_order_relaxed);
    lock.unlock();

    const Score& score = *mScore;
    // Continue from the same place in the new events
    mCursor = std::lower_bound(score.events.begin(), score.events.end(), start,
                               [](const Event& e, int64_t s) { return e.sample < s; }) - score.events.begin();
    if (start != mNextSample || !mSynth) {
        return; // a seek follows in Render and starts the right notes anyway
    }
    // Notes under the play position in the new score (same rule as Seek)
    std::array<uint8_t, 128> wanted {};
    for (const Note& note : score.notes) {
        if (note.start < start && start < note.end) {
            wanted[note.pitch] = std::max(wanted[note.pitch], note.velocity);
        }
    }
    for (int pitch = 0; pitch < 128; ++pitch) {
        if (mSounding[pitch] && !wanted[pitch]) {
            NoteOff(pitch); // removed, moved away or cut
        } else if (!mSounding[pitch] && wanted[pitch]) {
            NoteOn(pitch, wanted[pitch]); // added or moved under the play position
        }
    }
}

double NoteTrackSynthSequence::GetStartTime() const
{
    return mStartTime;
}

double NoteTrackSynthSequence::GetEndTime() const
{
    return mEndTime.load(std::memory_order_relaxed);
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
        mSounding.fill(0);
    }
    mChannel = channel;
    if (fluid_synth_program_select(fs, mChannel, mSynth->sfId, bank, program) != FLUID_OK
        && fluid_synth_program_select(fs, mChannel, mSynth->sfId, bank == 128 ? 128 : 0, 0) != FLUID_OK) {
        // daw/main: a SoundFont without that bank (a sampled instrument has only 0:0) plays its first preset
        fluid_synth_program_select(fs, mChannel, mSynth->sfId, 0, 0);
    }
    mBank = bank;
    mProgram = program;
}

void NoteTrackSynthSequence::ApplyFades(int64_t start, size_t len) const
{
    const int64_t end = start + static_cast<int64_t>(len);
    for (const Fade& f : mScore->fades) {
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

void NoteTrackSynthSequence::NoteOn(int pitch, int velocity) const
{
    fluid_synth_noteon(mSynth->synth, mChannel, pitch, velocity);
    mSounding[static_cast<size_t>(pitch)] = static_cast<uint8_t>(velocity);
}

void NoteTrackSynthSequence::NoteOff(int pitch) const
{
    fluid_synth_noteoff(mSynth->synth, mChannel, pitch);
    mSounding[static_cast<size_t>(pitch)] = 0;
}

void NoteTrackSynthSequence::Seek(int64_t sample) const
{
    if (!mSynth) {
        mNextSample = sample;
        return;
    }
    fluid_synth_t* fs = mSynth->synth;
    fluid_synth_all_sounds_off(fs, -1);
    mSounding.fill(0);

    const Score& score = *mScore;
    mCursor = std::lower_bound(score.events.begin(), score.events.end(), sample,
                               [](const Event& e, int64_t s) { return e.sample < s; }) - score.events.begin();
    // Notes already sounding at the new position start from here
    for (const Note& note : score.notes) {
        if (note.start < sample && sample < note.end) {
            NoteOn(note.pitch, note.velocity);
        }
    }
    mNextSample = sample;
}

void NoteTrackSynthSequence::Render(int64_t start, size_t len) const
{
    if (start == mCacheStart && len <= mCacheLen) {
        return; // another channel of the block just rendered
    }
    AdoptPendingScore(start); // daw/main: edits made while playing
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
    const std::vector<Event>& events = mScore->events;
    const int64_t end = start + static_cast<int64_t>(len);
    size_t pos = 0;
    while (pos < len) {
        const int64_t now = start + static_cast<int64_t>(pos);
        size_t chunk = len - pos;
        if (mCursor < events.size() && events[mCursor].sample < end) {
            chunk = static_cast<size_t>(std::max<int64_t>(0, events[mCursor].sample - now));
        }
        if (chunk > 0) {
            fluid_synth_write_float(fs, static_cast<int>(chunk), mLeft.data(), static_cast<int>(pos), 1,
                                    mRight.data(), static_cast<int>(pos), 1);
            pos += chunk;
        }
        // Apply every event that is due now
        const int64_t due = start + static_cast<int64_t>(pos);
        while (mCursor < events.size() && events[mCursor].sample <= due && events[mCursor].sample < end) {
            const Event& e = events[mCursor++];
            if (e.on) {
                NoteOn(e.pitch, e.velocity);
            } else {
                NoteOff(e.pitch);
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
//! daw/main: a pattern preview handed to the live callback; never changed once published
struct PreviewState {
    struct Event {
        int64_t frame;
        bool on;
        uint8_t pitch;
        uint8_t velocity;
    };
    std::shared_ptr<SynthInstance> synth;
    std::vector<Event> events; //!< sorted by frame (offs first at a frame), all before loopFrames
    int64_t loopFrames = 0;
    int bank = 0;
    int program = 0;
};

namespace {
void SelectProgram(SynthInstance& instance, int channel, int bank, int program)
{
    fluid_synth_t* fs = instance.synth;
    if (fluid_synth_program_select(fs, channel, instance.sfId, bank, program) != FLUID_OK
        && fluid_synth_program_select(fs, channel, instance.sfId, bank == 128 ? 128 : 0, 0) != FLUID_OK) {
        fluid_synth_program_select(fs, channel, instance.sfId, 0, 0); // daw/main: e.g. a sampled instrument
    }
}
}

struct LiveSynth::Impl {
    bool paInitialized = false;
    PaStream* stream = nullptr;
    double rate = 0.0;
    PaDeviceIndex device = paNoDevice;

    std::shared_ptr<SynthInstance> synth;               // owned by the main thread
    std::atomic<SynthInstance*> current { nullptr };   // what the callback renders
    std::atomic<uint64_t> callbacks { 0 };             // counts callbacks, for safe retirement
    std::vector<std::pair<std::shared_ptr<SynthInstance>, uint64_t> > retired;

    // daw/main: the highlighted track's effects (and the master's), run on everything this stream plays
    std::shared_ptr<LiveEffectChain> effects;              // main thread
    std::atomic<LiveEffectChain*> effectsCurrent { nullptr }; // what the callback runs
    std::vector<std::pair<std::shared_ptr<LiveEffectChain>, uint64_t> > retiredEffects;

    LiveEventQueue queue;
    std::string path;
    int channel = 0;                                   // callback-side channel (9 for drum kits)
    LiveEventQueue voiceQueue;                         // daw/main: producer = the voice input thread (ADR-0030)
    int voiceChannel = 1;                              // callback-side (9 for drum kits, shared with the keyboard)
    int bank = 0;
    int program = 0;

    // daw/main: pattern preview (its own synth, mixed after the keyboard's). Synths load on a
    // background thread (a big SoundFont takes a second or more), so these are guarded by previewMutex.
    std::mutex previewMutex;
    std::shared_ptr<PreviewState> preview;                // playing (published to the callback)
    std::shared_ptr<PreviewState> pendingPreview;         // waiting for its synth to load
    std::string pendingPath;
    std::vector<std::shared_ptr<SynthInstance> > previewCache; // loaded synths, newest last
    std::vector<std::string> loadingPaths;
    uint64_t streamEpoch = 0;                             // bumped when the stream closes (rate may change)
    std::vector<std::pair<std::shared_ptr<PreviewState>, uint64_t> > retiredPreviews;
    struct Loader {
        std::thread thread;
        std::shared_ptr<std::atomic<bool> > done;
    };
    std::vector<Loader> loaders;                          // main thread only
    static constexpr size_t PREVIEW_CACHE_SIZE = 3;
    std::atomic<PreviewState*> previewCurrent { nullptr }; // what the callback plays
    PreviewState* previewSeen = nullptr;                  // callback side from here on
    int64_t previewPos = 0;
    size_t previewIndex = 0;
    int previewChannel = 0;
    static constexpr int PREVIEW_SCRATCH_FRAMES = 1024;
    std::array<float, PREVIEW_SCRATCH_FRAMES * 2> previewScratch {};

    //! Audio callback: mixes the preview's next `frames` into `out` (interleaved stereo), looping
    void RenderPreview(float* out, unsigned long frames)
    {
        PreviewState* p = previewCurrent.load(std::memory_order_acquire);
        if (p != previewSeen) {
            previewSeen = p;
            previewPos = 0;
            previewIndex = 0;
            if (p) {
                fluid_synth_all_sounds_off(p->synth->synth, -1);
                previewChannel = p->bank == 128 ? 9 : 0;
                SelectProgram(*p->synth, previewChannel, p->bank, p->program);
            }
        }
        if (!p || p->loopFrames <= 0) {
            return;
        }
        fluid_synth_t* fs = p->synth->synth;
        const int64_t total = static_cast<int64_t>(frames);
        int64_t done = 0;
        while (done < total) {
            while (previewIndex < p->events.size() && p->events[previewIndex].frame <= previewPos) {
                const PreviewState::Event& e = p->events[previewIndex++];
                if (e.on) {
                    fluid_synth_noteon(fs, previewChannel, e.pitch, e.velocity);
                } else {
                    fluid_synth_noteoff(fs, previewChannel, e.pitch);
                }
            }
            if (previewPos >= p->loopFrames) {
                previewPos = 0;
                previewIndex = 0;
                continue;
            }
            const int64_t next = previewIndex < p->events.size() ? p->events[previewIndex].frame : p->loopFrames;
            const int64_t chunk = std::min({ next - previewPos, total - done, static_cast<int64_t>(PREVIEW_SCRATCH_FRAMES) });
            float* scratch = previewScratch.data();
            fluid_synth_write_float(fs, static_cast<int>(chunk), scratch, 0, 2, scratch, 1, 2);
            float* dst = out + done * 2;
            for (int64_t i = 0; i < chunk * 2; ++i) {
                dst[i] += scratch[i];
            }
            done += chunk;
            previewPos += chunk;
        }
    }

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
            while (self->voiceQueue.Pop(e)) {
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
                    SelectProgram(*instance, self->channel, bank, e.a);
                    self->voiceChannel = bank == 128 ? 9 : 1;
                    if (self->voiceChannel != self->channel) {
                        SelectProgram(*instance, self->voiceChannel, bank, e.a);
                    }
                    break;
                }
                case LiveEvent::AllOff: fluid_synth_all_notes_off(fs, -1);
                    break;
                }
            }
            while (self->voiceQueue.Pop(e)) {
                switch (e.type) {
                case LiveEvent::NoteOn: fluid_synth_noteon(fs, self->voiceChannel, e.a, e.b);
                    break;
                case LiveEvent::NoteOff: fluid_synth_noteoff(fs, self->voiceChannel, e.a);
                    break;
                case LiveEvent::AllOff: fluid_synth_all_notes_off(fs, self->voiceChannel);
                    break;
                default:
                    break;
                }
            }
            fluid_synth_write_float(fs, static_cast<int>(frames), out, 0, 2, out, 1, 2);
        }
        self->RenderPreview(out, frames);
        if (LiveEffectChain* chain = self->effectsCurrent.load(std::memory_order_acquire)) {
            chain->Process(out, frames);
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
        effectsCurrent.store(nullptr, std::memory_order_release);
        effects.reset(); // made for this stream's rate
        retiredEffects.clear();
        std::lock_guard lock(previewMutex);
        previewCurrent.store(nullptr, std::memory_order_release);
        preview.reset();
        pendingPreview.reset();
        pendingPath.clear();
        previewCache.clear(); // made for this stream's rate
        loadingPaths.clear();
        ++streamEpoch;
        retiredPreviews.clear();
        previewSeen = nullptr;
    }

    // ---- pattern preview (callers hold previewMutex unless said otherwise)

    std::shared_ptr<SynthInstance> CachedPreviewSynth(const std::string& soundFontPath) const
    {
        for (const auto& instance : previewCache) {
            if (instance->path == soundFontPath && instance->rate == rate) {
                return instance;
            }
        }
        return {};
    }

    void AddToPreviewCache(const std::shared_ptr<SynthInstance>& instance)
    {
        previewCache.erase(std::remove(previewCache.begin(), previewCache.end(), instance), previewCache.end());
        previewCache.push_back(instance);
        while (previewCache.size() > PREVIEW_CACHE_SIZE) {
            previewCache.erase(previewCache.begin());
        }
    }

    void PublishPreview(const std::shared_ptr<PreviewState>& state)
    {
        if (preview) {
            retiredPreviews.emplace_back(preview, callbacks.load(std::memory_order_acquire));
        }
        preview = state;
        previewCurrent.store(state.get(), std::memory_order_release);
    }

    //! Main thread, without the lock: load a SoundFont for previews in the background; when it is
    //! the one a pending preview waits for, that preview starts
    void LoadPreviewSynth(const std::string& soundFontPath)
    {
        uint64_t epoch = 0;
        {
            std::lock_guard lock(previewMutex);
            if (CachedPreviewSynth(soundFontPath)
                || std::find(loadingPaths.begin(), loadingPaths.end(), soundFontPath) != loadingPaths.end()) {
                return;
            }
            loadingPaths.push_back(soundFontPath);
            epoch = streamEpoch;
        }
        JoinFinishedLoaders();
        RegisterVorbisDecoder(); // sets a global: do it here rather than on the loader thread
        auto done = std::make_shared<std::atomic<bool> >(false);
        const double loadRate = rate;
        loaders.push_back({ std::thread([this, soundFontPath, loadRate, epoch, done]() {
            auto instance = MakeInstance(soundFontPath, loadRate);
            {
                std::lock_guard lock(previewMutex);
                if (epoch != streamEpoch) {
                    done->store(true, std::memory_order_release); // the stream closed meanwhile
                    return;
                }
                loadingPaths.erase(std::remove(loadingPaths.begin(), loadingPaths.end(), soundFontPath), loadingPaths.end());
                if (instance) {
                    AddToPreviewCache(instance);
                    if (pendingPreview && pendingPath == soundFontPath) {
                        pendingPreview->synth = instance;
                        PublishPreview(pendingPreview);
                        pendingPreview.reset();
                        pendingPath.clear();
                    }
                } else if (pendingPath == soundFontPath) {
                    pendingPreview.reset(); // couldn't load: the preview stays silent
                    pendingPath.clear();
                }
            }
            done->store(true, std::memory_order_release);
        }), done });
    }

    void JoinFinishedLoaders(bool all = false)
    {
        for (auto it = loaders.begin(); it != loaders.end();) {
            if (all || it->done->load(std::memory_order_acquire)) {
                it->thread.join();
                it = loaders.erase(it);
            } else {
                ++it;
            }
        }
    }

    //! Free retired synths the callback has certainly stopped using
    void Collect()
    {
        const uint64_t now = callbacks.load(std::memory_order_acquire);
        retired.erase(std::remove_if(retired.begin(), retired.end(), [&](const auto& r) {
            return !stream || now >= r.second + 2;
        }), retired.end());
        retiredEffects.erase(std::remove_if(retiredEffects.begin(), retiredEffects.end(), [&](const auto& r) {
            return !stream || now >= r.second + 2;
        }), retiredEffects.end());
        std::lock_guard lock(previewMutex);
        retiredPreviews.erase(std::remove_if(retiredPreviews.begin(), retiredPreviews.end(), [&](const auto& r) {
            return !stream || now >= r.second + 2;
        }), retiredPreviews.end());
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

void LiveSynth::ForgetSoundFont(const std::string& path)
{
    if (mImpl->path == path) {
        mImpl->path.clear(); // SetSound compares paths: an empty one makes it load the file again
    }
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

void LiveSynth::VoiceNoteOn(int pitch, int velocity)
{
    if (IsActive()) {
        mImpl->voiceQueue.Push({ LiveEvent::NoteOn, static_cast<uint8_t>(std::clamp(pitch, 0, 127)),
                                 static_cast<uint8_t>(std::clamp(velocity, 1, 127)), 0 });
    }
}

void LiveSynth::VoiceNoteOff(int pitch)
{
    if (IsActive()) {
        mImpl->voiceQueue.Push({ LiveEvent::NoteOff, static_cast<uint8_t>(std::clamp(pitch, 0, 127)), 0, 0 });
    }
}

void LiveSynth::VoiceAllNotesOff()
{
    if (IsActive()) {
        mImpl->voiceQueue.Push({ LiveEvent::AllOff, 0, 0, 0 });
    }
}

bool LiveSynth::StartPreview(const std::string& soundFontPath, int bank, int program, const std::vector<PreviewNote>& notes,
                             double loopSeconds)
{
    Impl& d = *mImpl;
    d.Collect();
    if (soundFontPath.empty() || !(loopSeconds > 0.0)) {
        StopPreview();
        return false;
    }
    if (!d.OpenStream()) {
        return false;
    }

    auto state = std::make_shared<PreviewState>();
    state->bank = bank;
    state->program = std::clamp(program, 0, 127);
    state->loopFrames = std::max<int64_t>(1, std::llround(loopSeconds * d.rate));
    for (const PreviewNote& n : notes) {
        const int64_t on = std::llround(std::max(0.0, n.start) * d.rate);
        if (on >= state->loopFrames - 1) {
            continue;
        }
        // Notes ringing past the loop end stop there, so the next time round starts clean
        const int64_t off = std::clamp<int64_t>(std::llround(n.end * d.rate), on + 1, state->loopFrames - 1);
        const auto pitch = static_cast<uint8_t>(std::clamp(n.pitch, 0, 127));
        state->events.push_back({ on, true, pitch, static_cast<uint8_t>(std::clamp(n.velocity, 1, 127)) });
        state->events.push_back({ off, false, pitch, 0 });
    }
    std::stable_sort(state->events.begin(), state->events.end(), [](const PreviewState::Event& a, const PreviewState::Event& b) {
        return a.frame != b.frame ? a.frame < b.frame : (!a.on && b.on);
    });

    {
        std::lock_guard lock(d.previewMutex);
        d.pendingPreview.reset();
        d.pendingPath.clear();
        if (auto instance = d.CachedPreviewSynth(soundFontPath)) {
            // The callback resets the synth when it sees the new preview
            state->synth = instance;
            d.AddToPreviewCache(instance);
            d.PublishPreview(state);
            return true;
        }
        // Not loaded yet: stop what plays now; this one starts once its SoundFont is loaded
        if (d.preview) {
            d.previewCurrent.store(nullptr, std::memory_order_release);
            d.retiredPreviews.emplace_back(d.preview, d.callbacks.load(std::memory_order_acquire));
            d.preview.reset();
        }
        d.pendingPreview = state;
        d.pendingPath = soundFontPath;
    }
    d.LoadPreviewSynth(soundFontPath);
    return true;
}

void LiveSynth::PreparePreview(const std::string& soundFontPath)
{
    Impl& d = *mImpl;
    if (soundFontPath.empty() || !d.OpenStream()) {
        return;
    }
    d.LoadPreviewSynth(soundFontPath);
}

void LiveSynth::StopPreview()
{
    Impl& d = *mImpl;
    {
        std::lock_guard lock(d.previewMutex);
        d.pendingPreview.reset();
        d.pendingPath.clear();
        if (d.preview) {
            d.previewCurrent.store(nullptr, std::memory_order_release);
            d.retiredPreviews.emplace_back(d.preview, d.callbacks.load(std::memory_order_acquire));
            d.preview.reset();
        }
    }
    d.Collect();
}

bool LiveSynth::IsPreviewing() const
{
    std::lock_guard lock(mImpl->previewMutex);
    return mImpl->preview != nullptr || mImpl->pendingPreview != nullptr;
}

void LiveSynth::SetEffects(std::shared_ptr<LiveEffectChain> chain)
{
    Impl& d = *mImpl;
    d.Collect();
    if (chain == d.effects) {
        return;
    }
    if (chain && (!d.stream || chain->SampleRate() != d.rate)) {
        chain.reset(); // built for another rate: the caller rebuilds it at StreamRate()
    }
    if (d.effects) {
        d.retiredEffects.emplace_back(d.effects, d.callbacks.load(std::memory_order_acquire));
    }
    d.effects = std::move(chain);
    d.effectsCurrent.store(d.effects.get(), std::memory_order_release);
}

std::shared_ptr<LiveEffectChain> LiveSynth::Effects() const
{
    return mImpl->effects;
}

double LiveSynth::StreamRate() const
{
    return mImpl->stream ? mImpl->rate : 0.0;
}

void LiveSynth::Shutdown()
{
    if (!mImpl) {
        return;
    }
    mImpl->JoinFinishedLoaders(true); // a loading SoundFont finishes first (it is dropped: no stream)
    mImpl->CloseStream();
    if (mImpl->paInitialized) {
        Pa_Terminate();
        mImpl->paInitialized = false;
    }
}
} // namespace notetracksynth
