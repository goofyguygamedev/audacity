/*
* Audacity: A Digital Audio Editor
*
* daw/main: plays a MIDI track (NoteTrack) through FluidSynth with a SoundFont.
*
* The synth is a regular playback sequence: AudioIO pulls rendered audio from it like it pulls
* samples from a wave track, so mute/solo, realtime effects, meters and MIDI-only projects work.
* The notes are copied when playback starts (main thread); the audio thread never touches the
* NoteTrack's Allegro sequence.
*/
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "au3-mixer/AudioIOSequences.h"
#include "au3-clip-processing/FadeSpline.h"

class NoteTrack;

namespace notetracksynth {
struct SynthInstance;

struct SoundFontPreset {
    int bank = 0;
    int program = 0;
    std::string name;
};

//! Main thread. Loads a SoundFont ahead of time so the first play doesn't wait for it.
NOTE_TRACK_API bool PreloadSoundFont(const std::string& path);
//! Main thread. The instruments in a SoundFont, sorted by bank then program; empty if it can't be read.
NOTE_TRACK_API std::vector<SoundFontPreset> ListPresets(const std::string& path);
//! Decodes an Ogg Vorbis blob (an .sf3 sample) to 16-bit PCM, first channel only. Any thread.
NOTE_TRACK_API bool DecodeVorbis(const uint8_t* data, size_t size, std::vector<int16_t>& out);

//! Plays notes from a MIDI keyboard right away (live monitoring), independent of the transport.
//! It has its own low-latency output stream on the playback device chosen in audio setup.
//! All methods are for the main thread; the audio callback only reads a lock-free event queue.
class NOTE_TRACK_API LiveSynth
{
public:
    static LiveSynth& Get();

    //! Use this sound; opens the output stream on first use. An empty path silences the synth.
    //! @return false if the SoundFont or the output stream couldn't be opened
    bool SetSound(const std::string& soundFontPath, int bank, int program);
    bool IsActive() const;

    void NoteOn(int pitch, int velocity);
    void NoteOff(int pitch);
    void ControlChange(int controller, int value);
    //! 0..16383, 8192 = centre
    void PitchBend(int value14);
    void AllNotesOff();

    //! Close the stream (app exit)
    void Shutdown();

    struct Impl;

private:
    LiveSynth();
    ~LiveSynth();
    std::unique_ptr<Impl> mImpl;
};
}

class NOTE_TRACK_API NoteTrackSynthSequence final : public PlayableSequence
{
public:
    //! Main thread. Null when the SoundFont can't be loaded (unless `silentIfUnavailable`: then a
    //! sequence that renders silence, e.g. so an export still has the track's channels).
    //! A track without notes renders silence.
    static std::shared_ptr<NoteTrackSynthSequence> Create(const NoteTrack& track, const std::string& soundFontPath, double rate,
                                                          bool silentIfUnavailable = false);


    ~NoteTrackSynthSequence() override;

    // WideSampleSequence
    size_t NChannels() const override { return 2; }
    //! The track's volume and pan, read live
    float GetChannelVolume(int channel) const override;
    double GetStartTime() const override;
    double GetEndTime() const override;
    double GetRate() const override { return mRate; }
    sampleFormat WidestEffectiveFormat() const override;
    bool HasTrivialEnvelope() const override { return true; }
    void GetEnvelopeValues(double* buffer, size_t bufferLen, double t0, bool backwards) const override;
    bool DoGet(size_t iChannel, size_t nBuffers, const samplePtr buffers[], sampleFormat format, sampleCount start, size_t len,
               bool backwards, fillFormat fill = FillFormat::fillZero, bool mayThrow = true,
               sampleCount* pNumWithinClips = nullptr) const override;

    // PlayableSequence
    const ChannelGroup* FindChannelGroup() const override;
    bool GetSolo() const override;
    bool GetMute() const override;

    // AudioGraph::Channel
    AudioGraph::ChannelType GetChannelType() const override;

    struct Event {
        int64_t sample;
        uint8_t on;
        uint8_t pitch;
        uint8_t velocity;
    };
    struct Note {
        int64_t start;
        int64_t end;
        uint8_t pitch;
        uint8_t velocity;
    };
    struct Fade {
        int64_t start;   //!< first sample of the fade
        int64_t length;  //!< samples
        bool fadeIn;
        FadeSpline curve;
    };

private:
    NoteTrackSynthSequence(std::shared_ptr<const NoteTrack> track, std::shared_ptr<notetracksynth::SynthInstance> synth, double rate);

    void Render(int64_t start, size_t len) const;
    void ApplyInstrument(int bank, int program) const;
    void ApplyFades(int64_t start, size_t len) const;
    void Seek(int64_t sample) const;

    const std::shared_ptr<const NoteTrack> mTrack;
    const std::shared_ptr<notetracksynth::SynthInstance> mSynth;
    const double mRate;
    double mStartTime = 0.0;
    double mEndTime = 0.0;
    mutable int mChannel = 0;
    std::vector<Event> mEvents;
    std::vector<Note> mNotes;
    std::vector<Fade> mFades;

    // Audio-thread state (the mixer reads forward; a jump means a seek or loop)
    mutable int64_t mNextSample = 0;
    mutable int mBank = -1;     //!< the instrument the synth plays now
    mutable int mProgram = -1;
    mutable size_t mCursor = 0;
    mutable int64_t mCacheStart = -1;
    mutable size_t mCacheLen = 0;
    mutable std::vector<float> mLeft;
    mutable std::vector<float> mRight;
};
