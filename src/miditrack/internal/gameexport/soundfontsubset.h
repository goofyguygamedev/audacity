/*
* Audacity: A Digital Audio Editor
*
* daw/main: reads SoundFont 2/3 files and writes a SoundFont 2 that holds only chosen presets
* (with the instruments and samples they use), for the game-engine music export.
*
* The default output is SF2 (16-bit PCM, version 2.01), the variant every SoundFont player reads
* (FluidSynth, TinySoundFont, MeltySynth/RustySynth, SpessaSynth, Godot/Unity MIDI players); SF3
* sources (Ogg Vorbis samples) are decoded. Optionally the output is SF3 (version 3.01, each sample
* an Ogg Vorbis stream, about 10x smaller), which fewer players read (FluidSynth, SpessaSynth,
* TinySoundFont built with stb_vorbis): SF3 samples are copied as they are, SF2 samples encoded.
* Pure C++: no Qt, no AU3.
*/
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace au::miditrack::gameexport {
//! Decodes one Ogg Vorbis blob to 16-bit mono PCM; false on failure
using VorbisDecoder = std::function<bool (const uint8_t* data, size_t size, std::vector<int16_t>& out)>;
//! Encodes 16-bit mono PCM as one Ogg Vorbis stream (an SF3 sample); false on failure
using VorbisEncoder = std::function<bool (const int16_t* pcm, size_t count, uint32_t sampleRate, std::vector<uint8_t>& out)>;

//! A parsed SoundFont (SF2 or SF3). Keeps the raw records so they can be copied unchanged.
class SoundFontFile
{
public:
    struct Preset {
        std::string name;
        int program = 0;
        int bank = 0;
    };

    //! Null (and `error` set) when the file can't be read or isn't a SoundFont
    static std::shared_ptr<SoundFontFile> load(const std::string& path, std::string* error = nullptr);
    static std::shared_ptr<SoundFontFile> parse(std::vector<uint8_t> bytes, std::string* error = nullptr);

    const std::vector<Preset>& presets() const { return m_presets; }
    //! Index of the preset with this bank/program, if any
    std::optional<size_t> findPreset(int bank, int program) const;
    //! What FluidSynth would play for this bank/program: the exact preset, else program 0 of the
    //! same kind (bank 128 for drum kits, bank 0 otherwise), like NoteTrackSynthSequence does
    std::optional<size_t> resolvePreset(int bank, int program) const;
    bool isSf3() const { return m_versionMajor >= 3; }
    //! INFO text chunks (INAM, ICOP, ICMT, ...) in file order
    const std::vector<std::pair<std::string, std::string> >& info() const { return m_info; }
    std::string infoValue(const std::string& id) const;

    // Raw records (SoundFont 2.04 spec, section 7), without the terminal records
    struct Bag {
        uint16_t genIndex = 0;
        uint16_t modIndex = 0;
    };
    struct Mod {
        uint16_t src = 0;
        uint16_t dest = 0;
        int16_t amount = 0;
        uint16_t amountSrc = 0;
        uint16_t trans = 0;
    };
    struct Gen {
        uint16_t oper = 0;
        uint16_t amount = 0;
    };
    struct PresetHeader {
        char name[20] {};
        uint16_t preset = 0;
        uint16_t bank = 0;
        uint16_t bagIndex = 0;
        uint32_t library = 0;
        uint32_t genre = 0;
        uint32_t morphology = 0;
    };
    struct Instrument {
        char name[20] {};
        uint16_t bagIndex = 0;
    };
    struct Sample {
        char name[20] {};
        uint32_t start = 0;
        uint32_t end = 0;
        uint32_t loopStart = 0;
        uint32_t loopEnd = 0;
        uint32_t sampleRate = 0;
        uint8_t originalPitch = 60;
        int8_t pitchCorrection = 0;
        uint16_t sampleLink = 0;
        uint16_t sampleType = 1;
    };

    // Including the terminal records, so bag/gen ranges are [i].index .. [i+1].index
    std::vector<PresetHeader> phdr;
    std::vector<Bag> pbag;
    std::vector<Mod> pmod;
    std::vector<Gen> pgen;
    std::vector<Instrument> inst;
    std::vector<Bag> ibag;
    std::vector<Mod> imod;
    std::vector<Gen> igen;
    std::vector<Sample> shdr;

    //! The smpl chunk (16-bit PCM for SF2, concatenated Ogg Vorbis blobs for SF3)
    const uint8_t* sampleData() const { return m_bytes.data() + m_smplOffset; }
    size_t sampleDataSize() const { return m_smplSize; }

private:
    std::vector<uint8_t> m_bytes;
    size_t m_smplOffset = 0;
    size_t m_smplSize = 0;
    int m_versionMajor = 2;
    int m_versionMinor = 1;
    std::vector<std::pair<std::string, std::string> > m_info;
    std::vector<Preset> m_presets;
};

//! Builds an SF2 from presets of one or more SoundFonts
class SoundFontSubsetBuilder
{
public:
    explicit SoundFontSubsetBuilder(VorbisDecoder decoder = {});

    //! Write SF3 (Ogg Vorbis samples) instead of SF2; `encoder` compresses samples that come from SF2 sources
    void setCompressed(VorbisEncoder encoder);
    bool isCompressed() const { return static_cast<bool>(m_encoder); }

    //! Copies preset `presetIndex` of `source`, renumbered to `bank`/`program`
    void addPreset(const std::shared_ptr<const SoundFontFile>& source, size_t presetIndex, int bank, int program);

    //! INFO fields of the output (name, comment, copyright, ...)
    void setInfo(const std::string& id, const std::string& value);

    //! The SF2 file; empty and `error` set on failure (e.g. a sample that can't be decoded)
    std::vector<uint8_t> build(std::string* error = nullptr) const;
    bool write(const std::string& path, std::string* error = nullptr) const;

    size_t presetCount() const { return m_presets.size(); }

private:
    struct PresetRef {
        std::shared_ptr<const SoundFontFile> source;
        size_t index;
        int bank;
        int program;
    };
    VorbisDecoder m_decoder;
    VorbisEncoder m_encoder;
    std::vector<PresetRef> m_presets;
    std::vector<std::pair<std::string, std::string> > m_info;
};
}
