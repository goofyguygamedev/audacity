/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030)
*/
#include "voiceinput.h"

#include <algorithm>
#include <array>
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

constexpr size_t CHUNK = 512;
constexpr size_t MAX_EVENTS = 64;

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

    // main thread → callback
    std::atomic<int> octave { 0 };
    std::atomic<double> gate { -45.0 };
    // callback → main thread
    std::atomic<double> level { -120.0 };
    std::atomic<int> note { -1 };

    // callback side
    std::array<float, CHUNK> mono {};
    std::array<VoiceEvent, MAX_EVENTS> events {};

    static int Callback(const void* input, void*, unsigned long frames, const PaStreamCallbackTimeInfo*, PaStreamCallbackFlags,
                        void* user)
    {
        auto* self = static_cast<Impl*>(user);
        VoiceTracker& tracker = *self->tracker;
        const int octave = self->octave.load(std::memory_order_relaxed);
        const double gate = self->gate.load(std::memory_order_relaxed);
        if (octave != tracker.settings().octaveShift || gate != tracker.settings().gateDb) {
            tracker.setSettings({ octave, gate });
        }
        const auto* in = static_cast<const float*>(input);
        LiveSynth& synth = LiveSynth::Get();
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
                    synth.VoiceNoteOn(e.pitch, e.velocity);
                } else {
                    synth.VoiceNoteOff(e.pitch);
                }
            }
            done += static_cast<unsigned long>(n);
        }
        self->level.store(tracker.levelDb(), std::memory_order_relaxed);
        self->note.store(tracker.soundingNote(), std::memory_order_relaxed);
        return paContinue;
    }
};

VoiceInput::VoiceInput()
    : m_impl(std::make_unique<Impl>())
{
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
    muse::settings()->valueChanged(OCTAVE_SHIFT).onReceive(this, [this](const muse::Val&) {
        applySettings();
        m_settingsChanged.notify();
    });
    muse::settings()->valueChanged(THRESHOLD).onReceive(this, [this](const muse::Val&) {
        applySettings();
        m_settingsChanged.notify();
    });
    applySettings();
}

void VoiceInput::applySettings()
{
    m_impl->octave.store(octaveShift(), std::memory_order_relaxed);
    m_impl->gate.store(thresholdDb(), std::memory_order_relaxed);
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
    d.tracker = std::make_unique<VoiceTracker>(rate);
    d.tracker->setSettings({ d.octave.load(), d.gate.load() });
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
    }
    LiveSynth::Get().VoiceAllNotesOff();
    d.tracker.reset();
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
