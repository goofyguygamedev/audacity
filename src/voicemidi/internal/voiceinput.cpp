/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030)
*/
#include "voiceinput.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>

#include "portaudio.h"

#include "framework/global/log.h"
#include "framework/global/settings.h"
#include "framework/global/translation.h"

#include "au3-audio-devices/AudioIOBase.h"
#include "au3-audio-devices/DeviceManager.h"
#include "au3-note-track/NoteTrackSynth.h"

#include "../voicetracker.h"

using namespace au::voicemidi;
using notetracksynth::LiveSynth;

namespace {
const muse::Settings::Key OCTAVE_SHIFT("voicemidi", "voicemidi/octaveShift");
const muse::Settings::Key THRESHOLD("voicemidi", "voicemidi/thresholdDb");
const muse::Settings::Key SENSITIVITY("voicemidi", "voicemidi/followSpeed");
const muse::Settings::Key CORRECTION("voicemidi", "voicemidi/correction");
const muse::Settings::Key USE_SONG_KEY("voicemidi", "voicemidi/useSongKey");
const muse::Settings::Key KEY_TONIC("voicemidi", "voicemidi/keyTonic");
const muse::Settings::Key SCALE("voicemidi", "voicemidi/scale");
const muse::Settings::Key PICKED_NOTES("voicemidi", "voicemidi/pickedNotes");
const muse::Settings::Key LOW_NOTE("voicemidi", "voicemidi/lowNote");
const muse::Settings::Key HIGH_NOTE("voicemidi", "voicemidi/highNote");
const muse::Settings::Key NOTE_LIMIT("voicemidi", "voicemidi/noteLimit");
const muse::Settings::Key NOTE_LIMIT_COUNT("voicemidi", "voicemidi/noteLimitCount");
const muse::Settings::Key NOTE_LIMIT_SECONDS("voicemidi", "voicemidi/noteLimitSeconds");

constexpr int C_MAJOR_NOTES = 0b101010110101;
constexpr int DEFAULT_LOW = 24;   // C1
constexpr int DEFAULT_HIGH = 108; // C8

constexpr size_t CHUNK = 512;
constexpr size_t MAX_EVENTS = 64;
constexpr size_t TIMED_QUEUE = 512; // sung notes waiting for the recorder (a power of two)

double clockSeconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

//! The PortAudio index of an input device named as audio setup lists it, on the audio-setup host
PaDeviceIndex inputDeviceIndex(const std::string& name)
{
    DeviceManager* dm = DeviceManager::Instance();
    const std::string host = AudioIOHost.Read().ToStdString(wxConvUTF8);
    if (!name.empty()) {
        const auto& maps = dm->GetInputDeviceMaps();
        for (const auto& map : maps) {
            if (map.hostString.ToStdString(wxConvUTF8) == host && MakeDeviceSourceString(&map, maps) == name) {
                return map.deviceIndex;
            }
        }
    }
    if (const DeviceSourceMap* def = dm->GetDefaultInputDevice(dm->GetHostIndex(host))) {
        return def->deviceIndex;
    }
    return Pa_GetDefaultInputDevice();
}
}

struct VoiceInput::Impl {
    bool paInitialized = false;
    PaStream* stream = nullptr;
    int channels = 1;
    std::unique_ptr<VoiceTracker> tracker; // made on the main thread, used by the callback

    // main thread → callback: written field by field, then `version` is bumped; the callback
    // re-reads them all when it sees a new version (a write during its read bumps it again)
    std::atomic<int> octave { 0 };
    std::atomic<bool> silenced { false }; // set by the main thread
    bool wasSilenced = false;             // the callback's own copy
    int lastVelocity = 100;               // of the note sounding, to strike it again on unmute
    std::atomic<double> gate { -45.0 };
    std::atomic<double> sensitivity { 0.5 };
    std::atomic<int> allowed { 0xFFF };
    std::atomic<int> low { 0 };
    std::atomic<int> high { 127 };
    std::atomic<double> minNoteSeconds { 0.0 };
    std::atomic<uint32_t> version { 1 };
    uint32_t seenVersion = 0; // callback side
    // callback → main thread
    std::atomic<double> level { -120.0 };
    std::atomic<int> note { -1 };
    std::atomic<double> heard { 0.0 };

    // callback → main thread: the sung notes with when they were sung (steady clock), for
    // recording. One producer (the callback; the main thread once the stream is stopped), one
    // consumer (the main thread); full = dropped.
    std::array<TimedVoiceNote, TIMED_QUEUE> timed {};
    std::atomic<size_t> timedWrite { 0 };
    std::atomic<size_t> timedRead { 0 };
    double rate = 48000.0;
    std::atomic<double> inputLatency { 0.0 };

    void pushTimed(int pitch, int velocity, double time)
    {
        const size_t w = timedWrite.load(std::memory_order_relaxed);
        if (w - timedRead.load(std::memory_order_acquire) >= TIMED_QUEUE) {
            return;
        }
        timed[w % TIMED_QUEUE] = TimedVoiceNote { pitch, velocity, time };
        timedWrite.store(w + 1, std::memory_order_release);
    }

    VoiceTrackerSettings readSettings() const
    {
        VoiceTrackerSettings s;
        s.octaveShift = octave.load(std::memory_order_relaxed);
        s.gateDb = gate.load(std::memory_order_relaxed);
        s.sensitivity = sensitivity.load(std::memory_order_relaxed);
        s.allowedNotes = static_cast<uint16_t>(allowed.load(std::memory_order_relaxed) & 0xFFF);
        s.lowNote = low.load(std::memory_order_relaxed);
        s.highNote = high.load(std::memory_order_relaxed);
        s.minNoteSeconds = minNoteSeconds.load(std::memory_order_relaxed);
        return s;
    }

    // callback side
    std::array<float, CHUNK> mono {};
    std::array<VoiceEvent, MAX_EVENTS> events {};

    static int Callback(const void* input, void*, unsigned long frames, const PaStreamCallbackTimeInfo*, PaStreamCallbackFlags,
                        void* user)
    {
        auto* self = static_cast<Impl*>(user);
        VoiceTracker& tracker = *self->tracker;
        const uint32_t version = self->version.load(std::memory_order_acquire);
        if (version != self->seenVersion) {
            self->seenVersion = version;
            tracker.setSettings(self->readSettings());
        }
        const auto* in = static_cast<const float*>(input);
        LiveSynth& synth = LiveSynth::Get();
        // Muted / not soloed: stop what sounds; unmuted mid-note: the note being sung sounds again.
        // Only this callback feeds the voice queue while the stream runs, so it does both.
        const bool silent = self->silenced.load(std::memory_order_relaxed);
        if (silent != self->wasSilenced) {
            self->wasSilenced = silent;
            if (silent) {
                synth.VoiceAllNotesOff();
            } else if (tracker.soundingNote() >= 0) {
                synth.VoiceNoteOn(tracker.soundingNote(), self->lastVelocity);
            }
        }
        // When the first frame of this block was sung: it arrives a buffer and the input latency late
        const double blockStart = clockSeconds() - self->inputLatency.load(std::memory_order_relaxed) - frames / self->rate;
        unsigned long done = 0;
        while (in && done < frames) {
            const size_t n = std::min<size_t>(CHUNK, frames - done);
            const float* src = in + done * self->channels;
            if (self->channels == 1) {
                std::copy(src, src + n, self->mono.begin());
            } else {
                const float scale = 1.0f / self->channels;
                for (size_t i = 0; i < n; ++i) {
                    float sum = 0.0f;
                    for (int c = 0; c < self->channels; ++c) {
                        sum += src[i * self->channels + c];
                    }
                    self->mono[i] = sum * scale;
                }
            }
            const size_t count = tracker.process(self->mono.data(), n, self->events.data(), self->events.size());
            for (size_t i = 0; i < count; ++i) {
                const VoiceEvent& e = self->events[i];
                if (e.type == VoiceEvent::Type::NoteOn) {
                    self->lastVelocity = e.velocity;
                    if (!silent) {
                        synth.VoiceNoteOn(e.pitch, e.velocity);
                    }
                } else {
                    synth.VoiceNoteOff(e.pitch);
                }
                const double sungAt = blockStart + (done + e.frame) / self->rate - e.delay;
                self->pushTimed(e.pitch, e.type == VoiceEvent::Type::NoteOn ? e.velocity : 0, sungAt);
            }
            done += static_cast<unsigned long>(n);
        }
        self->level.store(tracker.levelDb(), std::memory_order_relaxed);
        self->note.store(tracker.soundingNote(), std::memory_order_relaxed);
        self->heard.store(tracker.heardPitch(), std::memory_order_relaxed);
        return paContinue;
    }
};

VoiceInput::VoiceInput()
    : m_impl(std::make_unique<Impl>())
{
}

void VoiceInput::setSilenced(bool silenced)
{
    m_impl->silenced.store(silenced, std::memory_order_relaxed);
}

VoiceInput::~VoiceInput()
{
    stop();
    if (m_impl->paInitialized) {
        Pa_Terminate();
    }
}

void VoiceInput::init()
{
    muse::settings()->setDefaultValue(OCTAVE_SHIFT, muse::Val(0));
    muse::settings()->setDefaultValue(THRESHOLD, muse::Val(-45.0));
    muse::settings()->setDefaultValue(SENSITIVITY, muse::Val(0.5));
    muse::settings()->setDefaultValue(CORRECTION, muse::Val(static_cast<int>(Correction::Off)));
    muse::settings()->setDefaultValue(USE_SONG_KEY, muse::Val(true));
    muse::settings()->setDefaultValue(KEY_TONIC, muse::Val(0));
    muse::settings()->setDefaultValue(SCALE, muse::Val(SCALE_OF_KEY));
    muse::settings()->setDefaultValue(PICKED_NOTES, muse::Val(C_MAJOR_NOTES));
    muse::settings()->setDefaultValue(LOW_NOTE, muse::Val(DEFAULT_LOW));
    muse::settings()->setDefaultValue(HIGH_NOTE, muse::Val(DEFAULT_HIGH));
    muse::settings()->setDefaultValue(NOTE_LIMIT, muse::Val(false));
    muse::settings()->setDefaultValue(NOTE_LIMIT_COUNT, muse::Val(1));
    muse::settings()->setDefaultValue(NOTE_LIMIT_SECONDS, muse::Val(1.0));
    for (const auto& key : { OCTAVE_SHIFT, THRESHOLD, SENSITIVITY, CORRECTION, USE_SONG_KEY, KEY_TONIC, SCALE, PICKED_NOTES,
                             LOW_NOTE, HIGH_NOTE, NOTE_LIMIT, NOTE_LIMIT_COUNT, NOTE_LIMIT_SECONDS }) {
        muse::settings()->valueChanged(key).onReceive(this, [this](const muse::Val&) {
            applySettings();
            m_settingsChanged.notify();
        });
    }
    applySettings();
}

VoiceTrackerSettings VoiceInput::trackerSettings() const
{
    VoiceTrackerSettings s;
    s.octaveShift = octaveShift();
    s.gateDb = thresholdDb();
    s.sensitivity = sensitivity();
    s.allowedNotes = static_cast<uint16_t>(allowedNotes());
    s.lowNote = lowNote();
    s.highNote = highNote();
    s.minNoteSeconds = noteLimitEnabled() ? noteLimitSeconds() / noteLimitCount() : 0.0;
    return s;
}

void VoiceInput::applySettings()
{
    const VoiceTrackerSettings s = trackerSettings();
    Impl& d = *m_impl;
    d.octave.store(s.octaveShift, std::memory_order_relaxed);
    d.gate.store(s.gateDb, std::memory_order_relaxed);
    d.sensitivity.store(s.sensitivity, std::memory_order_relaxed);
    d.allowed.store(s.allowedNotes, std::memory_order_relaxed);
    d.low.store(s.lowNote, std::memory_order_relaxed);
    d.high.store(s.highNote, std::memory_order_relaxed);
    d.minNoteSeconds.store(s.minNoteSeconds, std::memory_order_relaxed);
    d.version.fetch_add(1, std::memory_order_release);
}

void VoiceInput::setSongKey(int tonic, bool minor)
{
    tonic = tonic >= 0 && tonic <= 11 ? tonic : -1;
    if (tonic == m_songTonic && minor == m_songMinor) {
        return;
    }
    m_songTonic = tonic;
    m_songMinor = minor;
    applySettings();
    m_settingsChanged.notify();
}

void VoiceInput::fail(const std::string& error)
{
    LOGW() << "Voice input: " << error;
    m_error = error;
    m_device.clear();
    m_listeningChanged.notify();
}

bool VoiceInput::start(const std::string& deviceName)
{
    stop();
    Impl& d = *m_impl;
    if (!d.paInitialized) {
        if (Pa_Initialize() != paNoError) {
            fail(muse::trc("voicemidi", "The audio system could not start"));
            return false;
        }
        d.paInitialized = true;
    }
    const PaDeviceIndex index = inputDeviceIndex(deviceName);
    const PaDeviceInfo* info = index >= 0 ? Pa_GetDeviceInfo(index) : nullptr;
    if (!info || info->maxInputChannels < 1) {
        fail(muse::trc("voicemidi", "no microphone found"));
        return false;
    }
    PaStreamParameters params {};
    params.device = index;
    params.channelCount = std::min(info->maxInputChannels, 2);
    params.sampleFormat = paFloat32;
    params.suggestedLatency = info->defaultLowInputLatency;
    const double rate = info->defaultSampleRate > 0 ? info->defaultSampleRate : 48000.0;

    d.channels = params.channelCount;
    d.rate = rate;
    d.inputLatency.store(0.0);
    d.tracker = std::make_unique<VoiceTracker>(rate);
    d.tracker->setSettings(d.readSettings());
    d.seenVersion = d.version.load();
    d.heard.store(0.0);
    d.level.store(-120.0);
    d.note.store(-1);

    PaError err = Pa_OpenStream(&d.stream, &params, nullptr, rate, paFramesPerBufferUnspecified, paClipOff, &Impl::Callback, &d);
    if (err != paNoError && params.channelCount > 1) {
        params.channelCount = 1; // some drivers only open what they natively have
        d.channels = 1;
        err = Pa_OpenStream(&d.stream, &params, nullptr, rate, paFramesPerBufferUnspecified, paClipOff, &Impl::Callback, &d);
    }
    if (err != paNoError) {
        d.stream = nullptr;
        fail(muse::trc("voicemidi", "the microphone could not be opened") + " (" + Pa_GetErrorText(err) + ")");
        return false;
    }
    if (Pa_StartStream(d.stream) != paNoError) {
        Pa_CloseStream(d.stream);
        d.stream = nullptr;
        fail(muse::trc("voicemidi", "the microphone could not be started"));
        return false;
    }
    d.inputLatency.store(Pa_GetStreamInfo(d.stream)->inputLatency); // read by the callback from its next block
    m_error.clear();
    m_device = deviceName.empty() ? std::string(info->name) : deviceName;
    LOGI() << "Voice input listening on " << m_device << " at " << rate << " Hz, " << d.channels << " channel(s), latency "
           << Pa_GetStreamInfo(d.stream)->inputLatency * 1000.0 << " ms";
    m_listeningChanged.notify();
    return true;
}

void VoiceInput::stop()
{
    Impl& d = *m_impl;
    if (!d.stream) {
        return;
    }
    Pa_StopStream(d.stream); // waits for the callback: from here on this thread is the voice queue's producer
    Pa_CloseStream(d.stream);
    d.stream = nullptr;
    std::array<VoiceEvent, 4> events;
    const size_t count = d.tracker ? d.tracker->flush(events.data(), events.size()) : 0;
    for (size_t i = 0; i < count; ++i) {
        LiveSynth::Get().VoiceNoteOff(events[i].pitch);
        d.pushTimed(events[i].pitch, 0, clockSeconds());
    }
    LiveSynth::Get().VoiceAllNotesOff();
    d.tracker.reset();
    d.heard.store(0.0);
    d.level.store(-120.0);
    d.note.store(-1);
    m_device.clear();
    m_listeningChanged.notify();
}

int VoiceInput::octaveShift() const
{
    return std::clamp(muse::settings()->value(OCTAVE_SHIFT).toInt(), -2, 2);
}

void VoiceInput::setOctaveShift(int octaves)
{
    muse::settings()->setSharedValue(OCTAVE_SHIFT, muse::Val(std::clamp(octaves, -2, 2)));
}

double VoiceInput::thresholdDb() const
{
    return std::clamp(muse::settings()->value(THRESHOLD).toDouble(), THRESHOLD_MIN_DB, THRESHOLD_MAX_DB);
}

void VoiceInput::setThresholdDb(double db)
{
    muse::settings()->setSharedValue(THRESHOLD, muse::Val(std::clamp(db, THRESHOLD_MIN_DB, THRESHOLD_MAX_DB)));
}

double VoiceInput::sensitivity() const
{
    return std::clamp(muse::settings()->value(SENSITIVITY).toDouble(), 0.0, 1.0);
}

void VoiceInput::setSensitivity(double sensitivity)
{
    muse::settings()->setSharedValue(SENSITIVITY, muse::Val(std::clamp(sensitivity, 0.0, 1.0)));
}

Correction VoiceInput::correction() const
{
    const int c = muse::settings()->value(CORRECTION).toInt();
    return c == 1 ? Correction::Key : c == 2 ? Correction::Notes : Correction::Off;
}

void VoiceInput::setCorrection(Correction correction)
{
    muse::settings()->setSharedValue(CORRECTION, muse::Val(static_cast<int>(correction)));
}

bool VoiceInput::useSongKey() const
{
    return muse::settings()->value(USE_SONG_KEY).toBool();
}

void VoiceInput::setUseSongKey(bool use)
{
    muse::settings()->setSharedValue(USE_SONG_KEY, muse::Val(use));
}

int VoiceInput::keyTonic() const
{
    return std::clamp(muse::settings()->value(KEY_TONIC).toInt(), 0, 11);
}

void VoiceInput::setKeyTonic(int tonic)
{
    muse::settings()->setSharedValue(KEY_TONIC, muse::Val(std::clamp(tonic, 0, 11)));
}

int VoiceInput::scale() const
{
    return std::clamp(muse::settings()->value(SCALE).toInt(), SCALE_OF_KEY, SCALE_KIND_COUNT - 1);
}

void VoiceInput::setScale(int scale)
{
    muse::settings()->setSharedValue(SCALE, muse::Val(std::clamp(scale, SCALE_OF_KEY, SCALE_KIND_COUNT - 1)));
}

int VoiceInput::pickedNotes() const
{
    return muse::settings()->value(PICKED_NOTES).toInt() & 0xFFF;
}

void VoiceInput::setPickedNotes(int mask)
{
    muse::settings()->setSharedValue(PICKED_NOTES, muse::Val(mask & 0xFFF));
}

int VoiceInput::lowNote() const
{
    return std::clamp(muse::settings()->value(LOW_NOTE).toInt(), 0, 127);
}

int VoiceInput::highNote() const
{
    return std::clamp(muse::settings()->value(HIGH_NOTE).toInt(), lowNote(), 127);
}

void VoiceInput::setRange(int low, int high)
{
    low = std::clamp(low, 0, 127);
    high = std::clamp(high, low, 127);
    muse::settings()->setSharedValue(LOW_NOTE, muse::Val(low));
    muse::settings()->setSharedValue(HIGH_NOTE, muse::Val(high));
}

bool VoiceInput::noteLimitEnabled() const
{
    return muse::settings()->value(NOTE_LIMIT).toBool();
}

void VoiceInput::setNoteLimitEnabled(bool enabled)
{
    muse::settings()->setSharedValue(NOTE_LIMIT, muse::Val(enabled));
}

int VoiceInput::noteLimitCount() const
{
    return std::clamp(muse::settings()->value(NOTE_LIMIT_COUNT).toInt(), 1, NOTE_LIMIT_MAX_COUNT);
}

void VoiceInput::setNoteLimitCount(int count)
{
    muse::settings()->setSharedValue(NOTE_LIMIT_COUNT, muse::Val(std::clamp(count, 1, NOTE_LIMIT_MAX_COUNT)));
}

double VoiceInput::noteLimitSeconds() const
{
    return std::clamp(muse::settings()->value(NOTE_LIMIT_SECONDS).toDouble(), NOTE_LIMIT_MIN_SECONDS, NOTE_LIMIT_MAX_SECONDS);
}

void VoiceInput::setNoteLimitSeconds(double seconds)
{
    muse::settings()->setSharedValue(NOTE_LIMIT_SECONDS, muse::Val(std::clamp(seconds, NOTE_LIMIT_MIN_SECONDS, NOTE_LIMIT_MAX_SECONDS)));
}

int VoiceInput::songKeyTonic() const
{
    return m_songTonic;
}

bool VoiceInput::songKeyMinor() const
{
    return m_songMinor;
}

int VoiceInput::allowedNotes() const
{
    switch (correction()) {
    case Correction::Off:
        return 0xFFF;
    case Correction::Notes:
        return pickedNotes();
    case Correction::Key:
        break;
    }
    // The song's key (C major when it has none) or the chosen tonic
    const bool song = useSongKey();
    const int tonic = song ? std::max(m_songTonic, 0) : keyTonic();
    const bool minor = song && m_songTonic >= 0 && m_songMinor;
    const int chosen = scale();
    const ScaleKind kind = chosen == SCALE_OF_KEY ? (minor ? ScaleKind::Minor : ScaleKind::Major) : static_cast<ScaleKind>(chosen);
    return scaleNotes(tonic, kind);
}

size_t VoiceInput::takeSungNotes(std::vector<SungNote>& out)
{
    Impl& d = *m_impl;
    const double now = clockSeconds();
    size_t r = d.timedRead.load(std::memory_order_relaxed);
    const size_t w = d.timedWrite.load(std::memory_order_acquire);
    size_t count = 0;
    for (; r != w; ++r, ++count) {
        const TimedVoiceNote& n = d.timed[r % TIMED_QUEUE];
        out.push_back(SungNote { n.pitch, n.velocity, std::max(0.0, now - n.time) });
    }
    d.timedRead.store(r, std::memory_order_release);
    return count;
}

double VoiceInput::heardPitch() const
{
    return m_impl->heard.load(std::memory_order_relaxed);
}

muse::async::Notification VoiceInput::settingsChanged() const
{
    return m_settingsChanged;
}

bool VoiceInput::isListening() const
{
    return m_impl->stream != nullptr;
}

std::string VoiceInput::deviceName() const
{
    return m_device;
}

std::string VoiceInput::lastError() const
{
    return m_error;
}

muse::async::Notification VoiceInput::listeningChanged() const
{
    return m_listeningChanged;
}

double VoiceInput::levelDb() const
{
    return m_impl->level.load(std::memory_order_relaxed);
}

int VoiceInput::playingNote() const
{
    return m_impl->note.load(std::memory_order_relaxed);
}
