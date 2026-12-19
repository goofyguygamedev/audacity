/*
* Audacity: A Digital Audio Editor
*
* daw/main: writes SoundFont 2 files (16-bit PCM, version 2.01) from samples and zones. Used by the
* sampler ("Make MIDI instrument from audio") and by the game music export's baked effects.
* Pure C++: no Qt, no AU3.
*/
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace au::miditrack::sf2 {
//! Generators (SoundFont 2.04 spec, section 8.1.2)
enum Generator : uint16_t {
    GEN_START_OFFSET = 0,
    GEN_START_COARSE_OFFSET = 4,
    GEN_INITIAL_FILTER_FC = 8,
    GEN_PAN = 17,
    GEN_ATTACK_VOL_ENV = 34,
    GEN_RELEASE_VOL_ENV = 38,
    GEN_INSTRUMENT = 41,
    GEN_KEY_RANGE = 43,
    GEN_VEL_RANGE = 44,
    GEN_INITIAL_ATTENUATION = 48,
    GEN_SAMPLE_ID = 53,
    GEN_SAMPLE_MODES = 54,
    GEN_EXCLUSIVE_CLASS = 57,
    GEN_OVERRIDING_ROOT_KEY = 58,
};

enum SampleType : uint16_t {
    MONO_SAMPLE = 1,
    RIGHT_SAMPLE = 2,
    LEFT_SAMPLE = 4,
};

//! Every sample is followed by this many zero frames (spec 7.10)
constexpr size_t SAMPLE_PADDING = 46;

struct Gen {
    uint16_t oper;
    uint16_t amount;
};

struct Mod {
    uint16_t src = 0;
    uint16_t dest = 0;
    int16_t amount = 0;
    uint16_t amountSrc = 0;
    uint16_t trans = 0;
};

//! A key or velocity range generator amount (lo in the low byte)
uint16_t range(int lo, int hi);
uint16_t signedAmount(int v);
//! Seconds as timecents, -12000..8000 (0 or less = the shortest)
int16_t timecents(double seconds);

//! Modulators that switch off the default "note-on velocity lowers the filter cutoff" modulator
//! (the spec's and FluidSynth's variant), for samples that already have their velocity's sound
std::vector<Mod> noVelocityFilterModulators();

class Sf2Writer
{
public:
    explicit Sf2Writer(double rate);

    uint32_t rate() const { return m_rate; }

    //! Adds sample data (one channel, [from, to) of `pcm`, clipped to -1..1); returns its sample index
    uint16_t addSample(const std::string& name, const std::vector<float>& pcm, size_t from, size_t to, uint8_t pitch,
                       size_t loopFrom, size_t loopTo);

    void link(uint16_t left, uint16_t right);

    //! Starts a new preset with its own instrument; the zones and modulators added after it go to
    //! it. Without any call, build() makes one preset (bank 0, program 0) named after its argument.
    void beginPreset(const std::string& name, int bank, int program);

    //! Modulators for the current instrument, written as its global zone
    void setInstrumentModulators(std::vector<Mod> mods);

    //! keyRange comes first and sampleID last; this adds them around `gens` (a velRange in `gens`
    //! is moved right after the keyRange, as the spec requires)
    void addZone(int keyLo, int keyHi, std::vector<Gen> gens, uint16_t sample);

    //! Replaces (or adds) an INFO text (ISFT, ICMT, ICOP, ...); INAM is build()'s name
    void setInfo(const std::string& id, const std::string& value);

    size_t sampleCount() const { return m_samples.size(); }
    size_t sampleFrames() const { return m_pcm.size(); }

    std::vector<uint8_t> build(const std::string& name) const;

private:
    struct SampleHeader {
        std::string name;
        uint32_t start = 0;
        uint32_t end = 0;
        uint32_t loopStart = 0;
        uint32_t loopEnd = 0;
        uint32_t rate = 44100;
        uint8_t originalPitch = 60;
        uint16_t link = 0;
        uint16_t type = MONO_SAMPLE;
    };
    struct Preset {
        std::string name;
        int bank = 0;
        int program = 0;
        std::vector<Mod> mods;
        std::vector<std::vector<Gen> > zones;
    };

    Preset& current();

    uint32_t m_rate;
    std::vector<int16_t> m_pcm;
    std::vector<SampleHeader> m_samples;
    std::vector<Preset> m_presets;
    bool m_explicitPresets = false;
    std::vector<std::pair<std::string, std::string> > m_info;
};
}
