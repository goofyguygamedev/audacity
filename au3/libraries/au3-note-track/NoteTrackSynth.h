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
class LiveEffectChain; // daw/main

struct SoundFontPreset {
    int bank = 0;
    int program = 0;
    std::string name;
};

//! Main thread. Loads a SoundFont ahead of time so the first play doesn't wait for it.
NOTE_TRACK_API bool PreloadSoundFont(const std::string& path);
//! Main thread. The instruments in a SoundFont, sorted by bank then program; empty if it can't be read.
NOTE_TRACK_API std::vector<SoundFontPreset> ListPresets(const std::string& path);
//! daw/main: the file at `path` changed or is gone: idle synths that loaded it are dropped and the
//! live synth loads it again at its next SetSound (playing sequences keep their copy until they end)
NOTE_TRACK_API void ForgetSoundFont(const std::string& path);
//! Decodes an Ogg Vorbis blob (an .sf3 sample) to 16-bit PCM, first channel only. Any thread.
NOTE_TRACK_API bool DecodeVorbis(const uint8_t* data, size_t size, std::vector<int16_t>& out);

//! daw/main: renders notes offline with the same synth settings as playback (FluidSynth's reverb
//! and chorus included), for baking track effects into instruments in the game music export.
//! One per thread; not for the audio thread.
class NOTE_TRACK_API OfflineNoteRenderer
{
public:
    //! Null when the SoundFont can't be loaded
    static std::unique_ptr<OfflineNoteRenderer> Create(const std::string& soundFontPath, double rate);
    ~OfflineNoteRenderer();

    OfflineNoteRenderer(const OfflineNoteRenderer&) = delete;
    OfflineNoteRenderer& operator=(const OfflineNoteRenderer&) = delete;

    double Rate() const { return mRate; }
    //! As playback picks it: drum kits (bank 128) on channel 10; a missing preset falls back like playback
    void SetInstrument(int bank, int program);
    void ControlChange(int controller, int value);
    void NoteOn(int pitch, int velocity);
    void NoteOff(int pitch);
    //! Renders the next `frames` frames into `left` and `right` (overwritten)
    void Render(size_t frames, float* left, float* right);
    //! Stops every voice and renders until reverb and chorus are silent, so the next note starts clean
    void Silence();

private:
    OfflineNoteRenderer(std::shared_ptr<SynthInstance> synth, double rate);

    std::shared_ptr<SynthInstance> mSynth;
    double mRate = 44100.0;
    int mChannel = 0;
};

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
    //! Load `path` again at the next SetSound, even if it is the current file (it changed on disk)
    void ForgetSoundFont(const std::string& path);

    void NoteOn(int pitch, int velocity);
    void NoteOff(int pitch);
    void ControlChange(int controller, int value);
    //! 0..16383, 8192 = centre
    void PitchBend(int value14);
    void AllNotesOff();

    //! daw/main: a note of a pattern preview, in seconds from the start of its loop
    struct PreviewNote {
        double start = 0.0;
        double end = 0.0;
        int pitch = 60;
        int velocity = 100;
    };
    //! daw/main: plays `notes` over and over (every `loopSeconds`) with their own sound, mixed with
    //! what the keyboard plays; replaces a preview that is already playing. Opens the stream if needed.
    //! @return false if the SoundFont or the output stream couldn't be opened
    bool StartPreview(const std::string& soundFontPath, int bank, int program, const std::vector<PreviewNote>& notes,
                      double loopSeconds);
    //! daw/main: start loading a SoundFont for previews in the background (e.g. when a pattern menu
    //! opens), so StartPreview with it can play at once. StartPreview loads it too, then starts late.
    void PreparePreview(const std::string& soundFontPath);
    void StopPreview();
    bool IsPreviewing() const;

    //! daw/main: run these effects on everything the stream plays (nullptr = none). A chain built
    //! for another rate than StreamRate() is refused. The old chain is freed once the callback is done with it.
    void SetEffects(std::shared_ptr<LiveEffectChain> chain);
    std::shared_ptr<LiveEffectChain> Effects() const;
    //! daw/main: the open stream's rate, 0 when closed
    double StreamRate() const;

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
