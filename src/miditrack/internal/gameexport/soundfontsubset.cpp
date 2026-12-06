/*
* Audacity: A Digital Audio Editor
*
* daw/main: see soundfontsubset.h. Record layouts follow the SoundFont 2.04 specification.
*/
#include "soundfontsubset.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>

using namespace au::miditrack::gameexport;

namespace {
constexpr uint16_t GEN_INSTRUMENT = 41;
constexpr uint16_t GEN_SAMPLE_ID = 53;
constexpr uint16_t SAMPLE_TYPE_COMPRESSED = 0x10; // SF3: the sample is an Ogg Vorbis blob
constexpr uint16_t SAMPLE_TYPE_ROM = 0x8000;
constexpr uint16_t SAMPLE_TYPE_LINKED_MASK = 0x02 | 0x04 | 0x08; // right, left, linked
constexpr size_t SAMPLE_PADDING = 46; // zero sample words after each sample (spec 7.10)

void setError(std::string* error, const std::string& message)
{
    if (error) {
        *error = message;
    }
}

class Reader
{
public:
    Reader(const uint8_t* data, size_t size)
        : m_data(data), m_size(size) {}

    bool has(size_t n) const { return m_pos + n <= m_size; }
    size_t pos() const { return m_pos; }
    void seek(size_t pos) { m_pos = pos; }
    void skip(size_t n) { m_pos += n; }

    uint8_t u8() { return m_data[m_pos++]; }
    uint16_t u16()
    {
        const uint16_t v = static_cast<uint16_t>(m_data[m_pos] | (m_data[m_pos + 1] << 8));
        m_pos += 2;
        return v;
    }

    uint32_t u32()
    {
        const uint32_t v = static_cast<uint32_t>(m_data[m_pos]) | (static_cast<uint32_t>(m_data[m_pos + 1]) << 8)
                           | (static_cast<uint32_t>(m_data[m_pos + 2]) << 16) | (static_cast<uint32_t>(m_data[m_pos + 3]) << 24);
        m_pos += 4;
        return v;
    }

    std::string id()
    {
        std::string s(reinterpret_cast<const char*>(m_data + m_pos), 4);
        m_pos += 4;
        return s;
    }

    void bytes(char* out, size_t n)
    {
        std::memcpy(out, m_data + m_pos, n);
        m_pos += n;
    }

private:
    const uint8_t* m_data;
    size_t m_size;
    size_t m_pos = 0;
};

class Writer
{
public:
    std::vector<uint8_t> out;

    void u8(uint8_t v) { out.push_back(v); }
    void u16(uint16_t v)
    {
        out.push_back(static_cast<uint8_t>(v & 0xFF));
        out.push_back(static_cast<uint8_t>(v >> 8));
    }

    void u32(uint32_t v)
    {
        for (int i = 0; i < 4; ++i) {
            out.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
        }
    }

    void id(const char* s) { out.insert(out.end(), s, s + 4); }
    void bytes(const void* data, size_t n)
    {
        const auto* p = static_cast<const uint8_t*>(data);
        out.insert(out.end(), p, p + n);
    }

    //! Starts a chunk; returns the position of its size field
    size_t begin(const char* chunkId)
    {
        id(chunkId);
        const size_t sizePos = out.size();
        u32(0);
        return sizePos;
    }

    //! Starts a RIFF/LIST chunk with its form type
    size_t beginList(const char* listId, const char* type)
    {
        const size_t pos = begin(listId);
        id(type);
        return pos;
    }

    void end(size_t sizePos)
    {
        const size_t size = out.size() - sizePos - 4;
        if (size % 2) {
            out.push_back(0); // chunks are word aligned; the pad byte isn't counted
        }
        for (int i = 0; i < 4; ++i) {
            out[sizePos + i] = static_cast<uint8_t>((size >> (8 * i)) & 0xFF);
        }
    }
};

std::string trimZeros(const char* data, size_t n)
{
    size_t len = 0;
    while (len < n && data[len] != '\0') {
        ++len;
    }
    return std::string(data, len);
}

template<typename Record, typename ParseOne>
bool parseRecords(Reader& r, uint32_t size, size_t recordSize, std::vector<Record>& out, ParseOne parseOne)
{
    if (size % recordSize != 0 || size / recordSize < 1) {
        return false;
    }
    const size_t count = size / recordSize;
    out.resize(count);
    for (size_t i = 0; i < count; ++i) {
        parseOne(r, out[i]);
    }
    return true;
}

void readBag(Reader& r, SoundFontFile::Bag& b)
{
    b.genIndex = r.u16();
    b.modIndex = r.u16();
}

void readMod(Reader& r, SoundFontFile::Mod& m)
{
    m.src = r.u16();
    m.dest = r.u16();
    m.amount = static_cast<int16_t>(r.u16());
    m.amountSrc = r.u16();
    m.trans = r.u16();
}

void readGen(Reader& r, SoundFontFile::Gen& g)
{
    g.oper = r.u16();
    g.amount = r.u16();
}

void writeBag(Writer& w, const SoundFontFile::Bag& b)
{
    w.u16(b.genIndex);
    w.u16(b.modIndex);
}

void writeMod(Writer& w, const SoundFontFile::Mod& m)
{
    w.u16(m.src);
    w.u16(m.dest);
    w.u16(static_cast<uint16_t>(m.amount));
    w.u16(m.amountSrc);
    w.u16(m.trans);
}

void writeGen(Writer& w, const SoundFontFile::Gen& g)
{
    w.u16(g.oper);
    w.u16(g.amount);
}

void setName(char (&name)[20], const std::string& value)
{
    std::memset(name, 0, sizeof(name));
    std::memcpy(name, value.data(), std::min<size_t>(value.size(), 19));
}

void writeInfoString(Writer& w, const std::string& chunkId, std::string value)
{
    // Most INFO strings are limited to 256 bytes including the terminator (ICMT: 65536)
    const size_t limit = chunkId == "ICMT" ? 65535 : 255;
    if (value.size() > limit) {
        value.resize(limit);
    }
    const size_t pos = w.begin(chunkId.c_str());
    w.bytes(value.data(), value.size());
    w.u8(0);
    if ((value.size() + 1) % 2) {
        w.u8(0); // INFO strings are padded to an even length, counted in the size
    }
    const size_t size = w.out.size() - pos - 4;
    for (int i = 0; i < 4; ++i) {
        w.out[pos + i] = static_cast<uint8_t>((size >> (8 * i)) & 0xFF);
    }
}
}

// ---------------------------------------------------------------------------
// SoundFontFile

std::shared_ptr<SoundFontFile> SoundFontFile::load(const std::string& path, std::string* error)
{
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in) {
        setError(error, "Can't open " + path);
        return {};
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return parse(std::move(bytes), error);
}

std::shared_ptr<SoundFontFile> SoundFontFile::parse(std::vector<uint8_t> bytes, std::string* error)
{
    auto file = std::shared_ptr<SoundFontFile>(new SoundFontFile());
    file->m_bytes = std::move(bytes);
    Reader r(file->m_bytes.data(), file->m_bytes.size());

    if (!r.has(12) || r.id() != "RIFF") {
        setError(error, "Not a RIFF file");
        return {};
    }
    const uint32_t riffSize = r.u32();
    if (r.id() != "sfbk") {
        setError(error, "Not a SoundFont (no sfbk form)");
        return {};
    }
    const size_t riffEnd = std::min<size_t>(file->m_bytes.size(), 8 + static_cast<size_t>(riffSize));

    bool havePdta = false;
    bool haveSmpl = false;
    while (r.pos() + 8 <= riffEnd) {
        const std::string chunkId = r.id();
        const uint32_t chunkSize = r.u32();
        const size_t chunkStart = r.pos();
        const size_t chunkEnd = chunkStart + chunkSize;
        if (chunkEnd > riffEnd) {
            setError(error, "Truncated chunk " + chunkId);
            return {};
        }
        if (chunkId == "LIST" && chunkSize >= 4) {
            const std::string listType = r.id();
            while (r.pos() + 8 <= chunkEnd) {
                const std::string subId = r.id();
                const uint32_t subSize = r.u32();
                const size_t subStart = r.pos();
                if (subStart + subSize > chunkEnd) {
                    setError(error, "Truncated chunk " + subId);
                    return {};
                }
                bool ok = true;
                if (listType == "INFO") {
                    if (subId == "ifil" && subSize >= 4) {
                        file->m_versionMajor = r.u16();
                        file->m_versionMinor = r.u16();
                    } else if (subId != "ifil" && subId != "iver") {
                        file->m_info.emplace_back(subId, trimZeros(reinterpret_cast<const char*>(file->m_bytes.data() + subStart),
                                                                   subSize));
                    }
                } else if (listType == "sdta") {
                    if (subId == "smpl") {
                        file->m_smplOffset = subStart;
                        file->m_smplSize = subSize;
                        haveSmpl = true;
                    }
                } else if (listType == "pdta") {
                    havePdta = true;
                    if (subId == "phdr") {
                        ok = parseRecords(r, subSize, 38, file->phdr, [](Reader& rr, PresetHeader& p) {
                            rr.bytes(p.name, 20);
                            p.preset = rr.u16();
                            p.bank = rr.u16();
                            p.bagIndex = rr.u16();
                            p.library = rr.u32();
                            p.genre = rr.u32();
                            p.morphology = rr.u32();
                        });
                    } else if (subId == "pbag") {
                        ok = parseRecords(r, subSize, 4, file->pbag, readBag);
                    } else if (subId == "pmod") {
                        ok = parseRecords(r, subSize, 10, file->pmod, readMod);
                    } else if (subId == "pgen") {
                        ok = parseRecords(r, subSize, 4, file->pgen, readGen);
                    } else if (subId == "inst") {
                        ok = parseRecords(r, subSize, 22, file->inst, [](Reader& rr, Instrument& i) {
                            rr.bytes(i.name, 20);
                            i.bagIndex = rr.u16();
                        });
                    } else if (subId == "ibag") {
                        ok = parseRecords(r, subSize, 4, file->ibag, readBag);
                    } else if (subId == "imod") {
                        ok = parseRecords(r, subSize, 10, file->imod, readMod);
                    } else if (subId == "igen") {
                        ok = parseRecords(r, subSize, 4, file->igen, readGen);
                    } else if (subId == "shdr") {
                        ok = parseRecords(r, subSize, 46, file->shdr, [](Reader& rr, Sample& s) {
                            rr.bytes(s.name, 20);
                            s.start = rr.u32();
                            s.end = rr.u32();
                            s.loopStart = rr.u32();
                            s.loopEnd = rr.u32();
                            s.sampleRate = rr.u32();
                            s.originalPitch = rr.u8();
                            s.pitchCorrection = static_cast<int8_t>(rr.u8());
                            s.sampleLink = rr.u16();
                            s.sampleType = rr.u16();
                        });
                    }
                }
                if (!ok) {
                    setError(error, "Malformed " + subId + " chunk");
                    return {};
                }
                r.seek(subStart + subSize + (subSize % 2));
            }
        }
        r.seek(chunkEnd + (chunkSize % 2));
    }

    if (!havePdta || !haveSmpl || file->phdr.size() < 2 || file->pbag.empty() || file->pgen.empty() || file->pmod.empty()
        || file->inst.size() < 2 || file->ibag.empty() || file->igen.empty() || file->imod.empty() || file->shdr.size() < 2) {
        setError(error, "Incomplete SoundFont (missing pdta or sample data)");
        return {};
    }

    // Check that every range stays inside its table, so copying never reads out of bounds
    for (size_t i = 0; i + 1 < file->phdr.size(); ++i) {
        if (file->phdr[i].bagIndex > file->phdr[i + 1].bagIndex || file->phdr[i + 1].bagIndex >= file->pbag.size()) {
            setError(error, "Bad preset bag index");
            return {};
        }
    }
    for (size_t i = 0; i + 1 < file->pbag.size(); ++i) {
        if (file->pbag[i + 1].genIndex >= file->pgen.size() || file->pbag[i + 1].modIndex >= file->pmod.size()
            || file->pbag[i].genIndex > file->pbag[i + 1].genIndex || file->pbag[i].modIndex > file->pbag[i + 1].modIndex) {
            setError(error, "Bad preset zone index");
            return {};
        }
    }
    for (size_t i = 0; i + 1 < file->inst.size(); ++i) {
        if (file->inst[i].bagIndex > file->inst[i + 1].bagIndex || file->inst[i + 1].bagIndex >= file->ibag.size()) {
            setError(error, "Bad instrument bag index");
            return {};
        }
    }
    for (size_t i = 0; i + 1 < file->ibag.size(); ++i) {
        if (file->ibag[i + 1].genIndex >= file->igen.size() || file->ibag[i + 1].modIndex >= file->imod.size()
            || file->ibag[i].genIndex > file->ibag[i + 1].genIndex || file->ibag[i].modIndex > file->ibag[i + 1].modIndex) {
            setError(error, "Bad instrument zone index");
            return {};
        }
    }

    for (size_t i = 0; i + 1 < file->phdr.size(); ++i) {
        const auto& p = file->phdr[i];
        file->m_presets.push_back({ trimZeros(p.name, 20), p.preset, p.bank });
    }
    return file;
}

std::optional<size_t> SoundFontFile::findPreset(int bank, int program) const
{
    for (size_t i = 0; i < m_presets.size(); ++i) {
        if (m_presets[i].bank == bank && m_presets[i].program == program) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<size_t> SoundFontFile::resolvePreset(int bank, int program) const
{
    if (auto exact = findPreset(bank, program)) {
        return exact;
    }
    return findPreset(bank == 128 ? 128 : 0, 0);
}

std::string SoundFontFile::infoValue(const std::string& id) const
{
    for (const auto& [key, value] : m_info) {
        if (key == id) {
            return value;
        }
    }
    return {};
}

// ---------------------------------------------------------------------------
// SoundFontSubsetBuilder

SoundFontSubsetBuilder::SoundFontSubsetBuilder(VorbisDecoder decoder)
    : m_decoder(std::move(decoder))
{
}

void SoundFontSubsetBuilder::setCompressed(VorbisEncoder encoder)
{
    m_encoder = std::move(encoder);
}

void SoundFontSubsetBuilder::addPreset(const std::shared_ptr<const SoundFontFile>& source, size_t presetIndex, int bank, int program)
{
    if (source && presetIndex < source->presets().size()) {
        m_presets.push_back({ source, presetIndex, bank, program });
    }
}

void SoundFontSubsetBuilder::setInfo(const std::string& id, const std::string& value)
{
    for (auto& entry : m_info) {
        if (entry.first == id) {
            entry.second = value;
            return;
        }
    }
    m_info.emplace_back(id, value);
}

namespace {
struct Output {
    std::vector<SoundFontFile::PresetHeader> phdr;
    std::vector<SoundFontFile::Bag> pbag;
    std::vector<SoundFontFile::Mod> pmod;
    std::vector<SoundFontFile::Gen> pgen;
    std::vector<SoundFontFile::Instrument> inst;
    std::vector<SoundFontFile::Bag> ibag;
    std::vector<SoundFontFile::Mod> imod;
    std::vector<SoundFontFile::Gen> igen;
    std::vector<SoundFontFile::Sample> shdr;
    std::vector<int16_t> samples;   //!< SF2: 16-bit PCM
    std::vector<uint8_t> blobs;     //!< SF3: concatenated Ogg Vorbis streams
};

struct SourceMaps {
    std::map<size_t, size_t> instruments;
    std::map<size_t, size_t> samples;
};

class Copier
{
public:
    Copier(Output& out, const VorbisDecoder& decoder, const VorbisEncoder& encoder)
        : m_out(out), m_decoder(decoder), m_encoder(encoder) {}

    bool failed() const { return !m_error.empty(); }
    const std::string& error() const { return m_error; }

    size_t sample(const SoundFontFile& src, SourceMaps& maps, size_t index)
    {
        if (auto it = maps.samples.find(index); it != maps.samples.end()) {
            return it->second;
        }
        const size_t newIndex = m_out.shdr.size();
        maps.samples[index] = newIndex;
        if (index + 1 >= src.shdr.size()) { // the terminal "EOS" record isn't a sample
            fail("Bad sample index");
            m_out.shdr.push_back({});
            return newIndex;
        }
        SoundFontFile::Sample s = src.shdr[index];
        m_out.shdr.push_back(s);
        if (m_encoder) {
            compressedSample(src, s, newIndex);
        } else {
            pcmSample(src, s, newIndex);
        }
        m_out.shdr[newIndex].sampleLink = 0;
        if (s.sampleType & SAMPLE_TYPE_LINKED_MASK) {
            // Stereo pairs: keep the partner too, linked to its new index
            if (s.sampleLink + 1u < src.shdr.size() && s.sampleLink != index) {
                const size_t partner = sample(src, maps, s.sampleLink);
                m_out.shdr[newIndex].sampleLink = static_cast<uint16_t>(partner);
            } else {
                // Broken link: play it as mono
                m_out.shdr[newIndex].sampleType = static_cast<uint16_t>(1 | (m_out.shdr[newIndex].sampleType & SAMPLE_TYPE_COMPRESSED));
            }
        }
        return newIndex;
    }

    //! SF2 output: 16-bit PCM followed by the 46 zero samples the spec asks for
    void pcmSample(const SoundFontFile& src, const SoundFontFile::Sample& s, size_t newIndex)
    {
        const size_t newStart = m_out.samples.size();
        int64_t loopStart = 0;
        int64_t loopEnd = 0;
        if (s.sampleType & SAMPLE_TYPE_ROM) {
            fail("ROM samples aren't supported");
        } else if (s.sampleType & SAMPLE_TYPE_COMPRESSED) {
            // SF3: start/end are byte offsets of an Ogg Vorbis blob; loops are relative to the decoded sample
            std::vector<int16_t> pcm;
            if (s.end <= s.start || s.end > src.sampleDataSize()) {
                fail("Bad compressed sample range");
            } else if (!m_decoder) {
                fail("Can't decode SF3 samples (no Vorbis decoder)");
            } else if (!m_decoder(src.sampleData() + s.start, s.end - s.start, pcm)) {
                fail(std::string("Can't decode sample ") + s.name);
            }
            m_out.samples.insert(m_out.samples.end(), pcm.begin(), pcm.end());
            loopStart = static_cast<int64_t>(newStart) + s.loopStart;
            loopEnd = static_cast<int64_t>(newStart) + s.loopEnd;
        } else {
            const size_t count = src.sampleDataSize() / 2;
            if (s.end < s.start || s.end > count) {
                fail("Bad sample range");
            } else {
                const auto* data = reinterpret_cast<const uint8_t*>(src.sampleData());
                for (uint32_t i = s.start; i < s.end; ++i) {
                    m_out.samples.push_back(static_cast<int16_t>(data[2 * i] | (data[2 * i + 1] << 8)));
                }
            }
            loopStart = static_cast<int64_t>(newStart) + (static_cast<int64_t>(s.loopStart) - s.start);
            loopEnd = static_cast<int64_t>(newStart) + (static_cast<int64_t>(s.loopEnd) - s.start);
        }
        const size_t newEnd = m_out.samples.size();
        m_out.samples.insert(m_out.samples.end(), SAMPLE_PADDING, 0);

        auto& o = m_out.shdr[newIndex];
        o.start = static_cast<uint32_t>(newStart);
        o.end = static_cast<uint32_t>(newEnd);
        o.loopStart = static_cast<uint32_t>(std::max<int64_t>(0, loopStart));
        o.loopEnd = static_cast<uint32_t>(std::max<int64_t>(0, loopEnd));
        o.sampleType = static_cast<uint16_t>(s.sampleType & ~SAMPLE_TYPE_COMPRESSED);
    }

    //! SF3 output: one Ogg Vorbis stream per sample; start/end are byte offsets, loops relative to the sample
    void compressedSample(const SoundFontFile& src, const SoundFontFile::Sample& s, size_t newIndex)
    {
        std::vector<uint8_t> blob;
        int64_t loopStart = 0;
        int64_t loopEnd = 0;
        if (s.sampleType & SAMPLE_TYPE_ROM) {
            fail("ROM samples aren't supported");
        } else if (s.sampleType & SAMPLE_TYPE_COMPRESSED) {
            // Already Ogg Vorbis: copy it as it is (no second lossy pass)
            if (s.end <= s.start || s.end > src.sampleDataSize()) {
                fail("Bad compressed sample range");
            } else {
                blob.assign(src.sampleData() + s.start, src.sampleData() + s.end);
            }
            loopStart = s.loopStart;
            loopEnd = s.loopEnd;
        } else {
            const size_t count = src.sampleDataSize() / 2;
            std::vector<int16_t> pcm;
            if (s.end < s.start || s.end > count) {
                fail("Bad sample range");
            } else {
                const uint8_t* data = src.sampleData();
                pcm.reserve(s.end - s.start);
                for (uint32_t i = s.start; i < s.end; ++i) {
                    pcm.push_back(static_cast<int16_t>(data[2 * i] | (data[2 * i + 1] << 8)));
                }
                if (!m_encoder(pcm.data(), pcm.size(), s.sampleRate, blob)) {
                    fail(std::string("Can't compress sample ") + s.name);
                }
            }
            loopStart = static_cast<int64_t>(s.loopStart) - s.start;
            loopEnd = static_cast<int64_t>(s.loopEnd) - s.start;
        }
        auto& o = m_out.shdr[newIndex];
        o.start = static_cast<uint32_t>(m_out.blobs.size());
        m_out.blobs.insert(m_out.blobs.end(), blob.begin(), blob.end());
        o.end = static_cast<uint32_t>(m_out.blobs.size());
        o.loopStart = static_cast<uint32_t>(std::max<int64_t>(0, loopStart));
        o.loopEnd = static_cast<uint32_t>(std::max<int64_t>(0, loopEnd));
        o.sampleType = static_cast<uint16_t>(s.sampleType | SAMPLE_TYPE_COMPRESSED);
    }

    size_t instrument(const SoundFontFile& src, SourceMaps& maps, size_t index)
    {
        if (auto it = maps.instruments.find(index); it != maps.instruments.end()) {
            return it->second;
        }
        const size_t newIndex = m_out.inst.size();
        maps.instruments[index] = newIndex;
        if (index + 1 >= src.inst.size()) { // the terminal "EOI" record isn't an instrument
            fail("Bad instrument index");
            m_out.inst.push_back({});
            return newIndex;
        }
        SoundFontFile::Instrument record = src.inst[index];
        record.bagIndex = static_cast<uint16_t>(m_out.ibag.size());
        m_out.inst.push_back(record);

        for (size_t b = src.inst[index].bagIndex; b < src.inst[index + 1].bagIndex; ++b) {
            m_out.ibag.push_back({ static_cast<uint16_t>(m_out.igen.size()), static_cast<uint16_t>(m_out.imod.size()) });
            for (size_t m = src.ibag[b].modIndex; m < src.ibag[b + 1].modIndex; ++m) {
                m_out.imod.push_back(src.imod[m]);
            }
            for (size_t g = src.ibag[b].genIndex; g < src.ibag[b + 1].genIndex; ++g) {
                SoundFontFile::Gen gen = src.igen[g];
                if (gen.oper == GEN_SAMPLE_ID) {
                    gen.amount = static_cast<uint16_t>(sample(src, maps, gen.amount));
                }
                m_out.igen.push_back(gen);
            }
            checkLimits();
        }
        return newIndex;
    }

    void preset(const SoundFontFile& src, SourceMaps& maps, size_t index, int bank, int program)
    {
        SoundFontFile::PresetHeader record = src.phdr[index];
        record.bank = static_cast<uint16_t>(bank);
        record.preset = static_cast<uint16_t>(program);
        record.bagIndex = static_cast<uint16_t>(m_out.pbag.size());
        m_out.phdr.push_back(record);

        for (size_t b = src.phdr[index].bagIndex; b < src.phdr[index + 1].bagIndex; ++b) {
            m_out.pbag.push_back({ static_cast<uint16_t>(m_out.pgen.size()), static_cast<uint16_t>(m_out.pmod.size()) });
            for (size_t m = src.pbag[b].modIndex; m < src.pbag[b + 1].modIndex; ++m) {
                m_out.pmod.push_back(src.pmod[m]);
            }
            for (size_t g = src.pbag[b].genIndex; g < src.pbag[b + 1].genIndex; ++g) {
                SoundFontFile::Gen gen = src.pgen[g];
                if (gen.oper == GEN_INSTRUMENT) {
                    gen.amount = static_cast<uint16_t>(instrument(src, maps, gen.amount));
                }
                m_out.pgen.push_back(gen);
            }
            checkLimits();
        }
    }

private:
    void fail(const std::string& message)
    {
        if (m_error.empty()) {
            m_error = message;
        }
    }

    void checkLimits()
    {
        // Record indices are 16-bit in SF2 (the terminal record needs one more)
        constexpr size_t maxIndex = std::numeric_limits<uint16_t>::max() - 1;
        if (m_out.pbag.size() > maxIndex || m_out.pgen.size() > maxIndex || m_out.pmod.size() > maxIndex
            || m_out.ibag.size() > maxIndex || m_out.igen.size() > maxIndex || m_out.imod.size() > maxIndex
            || m_out.shdr.size() > maxIndex || m_out.inst.size() > maxIndex) {
            fail("Too many instruments for one SoundFont");
        }
    }

    Output& m_out;
    const VorbisDecoder& m_decoder;
    const VorbisEncoder& m_encoder;
    std::string m_error;
};
}

std::vector<uint8_t> SoundFontSubsetBuilder::build(std::string* error) const
{
    if (m_presets.empty()) {
        setError(error, "No presets to write");
        return {};
    }

    // Presets in bank/program order, as most SoundFonts store them
    std::vector<PresetRef> presets = m_presets;
    std::stable_sort(presets.begin(), presets.end(), [](const PresetRef& a, const PresetRef& b) {
        return a.bank != b.bank ? a.bank < b.bank : a.program < b.program;
    });

    Output out;
    Copier copier(out, m_decoder, m_encoder);
    std::map<const SoundFontFile*, SourceMaps> maps;
    for (const PresetRef& ref : presets) {
        copier.preset(*ref.source, maps[ref.source.get()], ref.index, ref.bank, ref.program);
    }
    if (copier.failed()) {
        setError(error, copier.error());
        return {};
    }
    if (out.samples.size() > std::numeric_limits<uint32_t>::max() / 2 || out.blobs.size() > std::numeric_limits<uint32_t>::max()) {
        setError(error, "Sample data too large for SF2");
        return {};
    }

    // Terminal records
    SoundFontFile::PresetHeader eop;
    setName(eop.name, "EOP");
    eop.bagIndex = static_cast<uint16_t>(out.pbag.size());
    out.pbag.push_back({ static_cast<uint16_t>(out.pgen.size()), static_cast<uint16_t>(out.pmod.size()) });
    out.pmod.push_back({});
    out.pgen.push_back({});
    out.phdr.push_back(eop);
    SoundFontFile::Instrument eoi;
    setName(eoi.name, "EOI");
    eoi.bagIndex = static_cast<uint16_t>(out.ibag.size());
    out.ibag.push_back({ static_cast<uint16_t>(out.igen.size()), static_cast<uint16_t>(out.imod.size()) });
    out.imod.push_back({});
    out.igen.push_back({});
    out.inst.push_back(eoi);
    SoundFontFile::Sample eos;
    setName(eos.name, "EOS");
    eos.sampleType = 0;
    eos.originalPitch = 0;
    out.shdr.push_back(eos);

    Writer w;
    const size_t riff = w.beginList("RIFF", "sfbk");

    // INFO: version 2.01, the EMU8000 sound engine tag and a name are required, in this order
    const size_t info = w.beginList("LIST", "INFO");
    {
        const size_t ifil = w.begin("ifil");
        w.u16(m_encoder ? 3 : 2); // SF3 files say version 3 (FluidSynth's convention)
        w.u16(1);
        w.end(ifil);
    }
    writeInfoString(w, "isng", "EMU8000");
    std::string name = "Subset";
    for (const auto& [key, value] : m_info) {
        if (key == "INAM") {
            name = value;
        }
    }
    writeInfoString(w, "INAM", name);
    for (const auto& [key, value] : m_info) {
        if (key.size() == 4 && key != "INAM" && key != "isng" && key != "ifil" && !value.empty()) {
            writeInfoString(w, key, value);
        }
    }
    w.end(info);

    const size_t sdta = w.beginList("LIST", "sdta");
    {
        const size_t smpl = w.begin("smpl");
        if (m_encoder) {
            w.bytes(out.blobs.data(), out.blobs.size());
        } else {
            for (int16_t v : out.samples) {
                w.u16(static_cast<uint16_t>(v));
            }
        }
        w.end(smpl);
    }
    w.end(sdta);

    const size_t pdta = w.beginList("LIST", "pdta");
    {
        size_t c = w.begin("phdr");
        for (const auto& p : out.phdr) {
            w.bytes(p.name, 20);
            w.u16(p.preset);
            w.u16(p.bank);
            w.u16(p.bagIndex);
            w.u32(p.library);
            w.u32(p.genre);
            w.u32(p.morphology);
        }
        w.end(c);
        c = w.begin("pbag");
        for (const auto& b : out.pbag) {
            writeBag(w, b);
        }
        w.end(c);
        c = w.begin("pmod");
        for (const auto& m : out.pmod) {
            writeMod(w, m);
        }
        w.end(c);
        c = w.begin("pgen");
        for (const auto& g : out.pgen) {
            writeGen(w, g);
        }
        w.end(c);
        c = w.begin("inst");
        for (const auto& i : out.inst) {
            w.bytes(i.name, 20);
            w.u16(i.bagIndex);
        }
        w.end(c);
        c = w.begin("ibag");
        for (const auto& b : out.ibag) {
            writeBag(w, b);
        }
        w.end(c);
        c = w.begin("imod");
        for (const auto& m : out.imod) {
            writeMod(w, m);
        }
        w.end(c);
        c = w.begin("igen");
        for (const auto& g : out.igen) {
            writeGen(w, g);
        }
        w.end(c);
        c = w.begin("shdr");
        for (const auto& s : out.shdr) {
            w.bytes(s.name, 20);
            w.u32(s.start);
            w.u32(s.end);
            w.u32(s.loopStart);
            w.u32(s.loopEnd);
            w.u32(s.sampleRate);
            w.u8(s.originalPitch);
            w.u8(static_cast<uint8_t>(s.pitchCorrection));
            w.u16(s.sampleLink);
            w.u16(s.sampleType);
        }
        w.end(c);
    }
    w.end(pdta);
    w.end(riff);
    return std::move(w.out);
}

bool SoundFontSubsetBuilder::write(const std::string& path, std::string* error) const
{
    const std::vector<uint8_t> bytes = build(error);
    if (bytes.empty()) {
        return false;
    }
    std::ofstream out(std::filesystem::u8path(path), std::ios::binary | std::ios::trunc);
    if (!out) {
        setError(error, "Can't write " + path);
        return false;
    }
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!out) {
        setError(error, "Can't write " + path);
        return false;
    }
    return true;
}
