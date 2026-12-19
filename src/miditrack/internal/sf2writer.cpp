/*
* Audacity: A Digital Audio Editor
*
* daw/main: see sf2writer.h
*/
#include "sf2writer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace au::miditrack::sf2 {
namespace {
struct Bytes {
    std::vector<uint8_t> data;

    void u8(uint8_t v) { data.push_back(v); }
    void u16(uint16_t v)
    {
        u8(static_cast<uint8_t>(v & 0xFF));
        u8(static_cast<uint8_t>(v >> 8));
    }
    void i16(int16_t v) { u16(static_cast<uint16_t>(v)); }
    void u32(uint32_t v)
    {
        u16(static_cast<uint16_t>(v & 0xFFFF));
        u16(static_cast<uint16_t>(v >> 16));
    }
    void tag(const char* t) { data.insert(data.end(), t, t + 4); }
    void fixedName(const std::string& name) // 20 bytes, zero-terminated
    {
        char buf[20] {};
        std::memcpy(buf, name.data(), std::min<size_t>(name.size(), 19));
        data.insert(data.end(), buf, buf + 20);
    }
    void append(const Bytes& other) { data.insert(data.end(), other.data.begin(), other.data.end()); }
};

Bytes chunk(const char* id, const Bytes& body)
{
    Bytes out;
    out.tag(id);
    out.u32(static_cast<uint32_t>(body.data.size()));
    out.append(body);
    if (body.data.size() % 2) {
        out.u8(0);
    }
    return out;
}

Bytes list(const char* type, const std::vector<Bytes>& chunks)
{
    Bytes body;
    body.tag(type);
    for (const Bytes& c : chunks) {
        body.append(c);
    }
    return chunk("LIST", body);
}

Bytes textChunk(const char* id, const std::string& text)
{
    Bytes body;
    body.data.assign(text.begin(), text.end());
    body.u8(0);
    if (body.data.size() % 2) {
        body.u8(0);
    }
    return chunk(id, body);
}

void writeMod(Bytes& b, const Mod& m)
{
    b.u16(m.src);
    b.u16(m.dest);
    b.i16(m.amount);
    b.u16(m.amountSrc);
    b.u16(m.trans);
}
}

uint16_t range(int lo, int hi)
{
    return static_cast<uint16_t>((std::clamp(hi, 0, 127) << 8) | std::clamp(lo, 0, 127));
}

uint16_t signedAmount(int v)
{
    return static_cast<uint16_t>(static_cast<int16_t>(std::clamp(v, -32768, 32767)));
}

int16_t timecents(double seconds)
{
    if (seconds <= 0.0) {
        return -12000;
    }
    return static_cast<int16_t>(std::clamp(std::lround(1200.0 * std::log2(seconds)), -12000L, 8000L));
}

std::vector<Mod> noVelocityFilterModulators()
{
    // Spec 2.01/2.04 default modulator 3: velocity (concave, negative, unipolar) -> initial filter cutoff
    // FluidSynth's own form: velocity (linear, negative, unipolar) x velocity (switch) -> cutoff.
    // An instrument modulator with the same sources and destination replaces the default one.
    return {
        Mod { 0x0502, GEN_INITIAL_FILTER_FC, 0, 0x0000, 0 },
        Mod { 0x0102, GEN_INITIAL_FILTER_FC, 0, 0x0C02, 0 },
    };
}

Sf2Writer::Sf2Writer(double rate)
    : m_rate(static_cast<uint32_t>(std::lround(std::clamp(rate, 400.0, 384000.0))))
{
    m_info = {
        { "ISFT", "Audacity (daw fork) sampler" },
        { "ICMT", "Made from audio with Make MIDI instrument from audio" },
    };
}

uint16_t Sf2Writer::addSample(const std::string& name, const std::vector<float>& pcm, size_t from, size_t to, uint8_t pitch,
                              size_t loopFrom, size_t loopTo)
{
    SampleHeader h;
    h.name = name;
    h.start = static_cast<uint32_t>(m_pcm.size());
    to = std::min(to, pcm.size());
    from = std::min(from, to);
    for (size_t i = from; i < to; ++i) {
        const float s = std::clamp(pcm[i], -1.0f, 1.0f);
        m_pcm.push_back(static_cast<int16_t>(std::lround(s * 32767.0f)));
    }
    h.end = static_cast<uint32_t>(m_pcm.size());
    m_pcm.insert(m_pcm.end(), SAMPLE_PADDING, 0);
    const size_t length = to - from;
    loopFrom = std::min(loopFrom, length);
    loopTo = std::clamp(loopTo, loopFrom, length);
    h.loopStart = h.start + static_cast<uint32_t>(loopFrom);
    h.loopEnd = h.start + static_cast<uint32_t>(loopTo);
    h.rate = m_rate;
    h.originalPitch = pitch;
    m_samples.push_back(h);
    return static_cast<uint16_t>(m_samples.size() - 1);
}

void Sf2Writer::link(uint16_t left, uint16_t right)
{
    m_samples[left].type = LEFT_SAMPLE;
    m_samples[left].link = right;
    m_samples[right].type = RIGHT_SAMPLE;
    m_samples[right].link = left;
}

void Sf2Writer::beginPreset(const std::string& name, int bank, int program)
{
    if (!m_explicitPresets) {
        // Zones added before the first explicit preset stay in the implicit one
        if (!m_presets.empty() && m_presets.front().zones.empty() && m_presets.front().mods.empty()) {
            m_presets.clear();
        }
        m_explicitPresets = true;
    }
    Preset p;
    p.name = name;
    p.bank = std::clamp(bank, 0, 128);
    p.program = std::clamp(program, 0, 127);
    m_presets.push_back(std::move(p));
}

Sf2Writer::Preset& Sf2Writer::current()
{
    if (m_presets.empty()) {
        m_presets.emplace_back();
    }
    return m_presets.back();
}

void Sf2Writer::setInstrumentModulators(std::vector<Mod> mods)
{
    current().mods = std::move(mods);
}

void Sf2Writer::addZone(int keyLo, int keyHi, std::vector<Gen> gens, uint16_t sample)
{
    std::vector<Gen> zone;
    zone.push_back({ GEN_KEY_RANGE, range(keyLo, keyHi) });
    auto vel = std::find_if(gens.begin(), gens.end(), [](const Gen& g) { return g.oper == GEN_VEL_RANGE; });
    if (vel != gens.end()) {
        zone.push_back(*vel);
        gens.erase(vel);
    }
    zone.insert(zone.end(), gens.begin(), gens.end());
    zone.push_back({ GEN_SAMPLE_ID, sample });
    current().zones.push_back(std::move(zone));
}

void Sf2Writer::setInfo(const std::string& id, const std::string& value)
{
    for (auto& [key, text] : m_info) {
        if (key == id) {
            text = value;
            return;
        }
    }
    m_info.emplace_back(id, value);
}

std::vector<uint8_t> Sf2Writer::build(const std::string& name) const
{
    std::vector<Preset> presets = m_presets;
    if (presets.empty()) {
        presets.emplace_back();
    }
    if (!m_explicitPresets) {
        presets.front().name = name;
        presets.front().bank = 0;
        presets.front().program = 0;
    }

    // INFO
    Bytes ifil;
    ifil.u16(2);
    ifil.u16(1);
    std::vector<Bytes> infoChunks {
        chunk("ifil", ifil),
        textChunk("isng", "EMU8000"),
        textChunk("INAM", name),
    };
    for (const auto& [id, text] : m_info) {
        if (id.size() == 4 && !text.empty()) {
            infoChunks.push_back(textChunk(id.c_str(), text));
        }
    }
    const Bytes info = list("INFO", infoChunks);

    // sdta
    Bytes smpl;
    smpl.data.reserve(m_pcm.size() * 2);
    for (const int16_t s : m_pcm) {
        smpl.i16(s);
    }
    const Bytes sdta = list("sdta", { chunk("smpl", smpl) });

    // pdta: each preset -> its own instrument, one preset zone each
    Bytes phdr;
    Bytes pbag;
    Bytes pgen;
    for (size_t i = 0; i < presets.size(); ++i) {
        phdr.fixedName(presets[i].name);
        phdr.u16(static_cast<uint16_t>(presets[i].program));
        phdr.u16(static_cast<uint16_t>(presets[i].bank));
        phdr.u16(static_cast<uint16_t>(i)); // bag index
        phdr.u32(0);
        phdr.u32(0);
        phdr.u32(0);

        pbag.u16(static_cast<uint16_t>(i));
        pbag.u16(0);

        pgen.u16(GEN_INSTRUMENT);
        pgen.u16(static_cast<uint16_t>(i));
    }
    phdr.fixedName("EOP");
    phdr.u16(0);
    phdr.u16(0);
    phdr.u16(static_cast<uint16_t>(presets.size()));
    phdr.u32(0);
    phdr.u32(0);
    phdr.u32(0);
    pbag.u16(static_cast<uint16_t>(presets.size()));
    pbag.u16(0);
    pgen.u16(0);
    pgen.u16(0);

    Bytes pmod;
    for (int i = 0; i < 10; ++i) {
        pmod.u8(0);
    }

    Bytes inst;
    Bytes ibag;
    Bytes igen;
    Bytes imod;
    uint16_t bagIndex = 0;
    uint16_t genIndex = 0;
    uint16_t modIndex = 0;
    for (const Preset& p : presets) {
        inst.fixedName(p.name);
        inst.u16(bagIndex);
        if (!p.mods.empty()) {
            // Global zone: modulators only (no sampleID)
            ibag.u16(genIndex);
            ibag.u16(modIndex);
            ++bagIndex;
            for (const Mod& m : p.mods) {
                writeMod(imod, m);
                ++modIndex;
            }
        }
        for (const auto& zone : p.zones) {
            ibag.u16(genIndex);
            ibag.u16(modIndex);
            ++bagIndex;
            for (const Gen& g : zone) {
                igen.u16(g.oper);
                igen.u16(g.amount);
                ++genIndex;
            }
        }
    }
    inst.fixedName("EOI");
    inst.u16(bagIndex);
    ibag.u16(genIndex);
    ibag.u16(modIndex);
    igen.u16(0);
    igen.u16(0);
    for (int i = 0; i < 10; ++i) {
        imod.u8(0);
    }

    Bytes shdr;
    for (const SampleHeader& h : m_samples) {
        shdr.fixedName(h.name);
        shdr.u32(h.start);
        shdr.u32(h.end);
        shdr.u32(h.loopStart);
        shdr.u32(h.loopEnd);
        shdr.u32(h.rate);
        shdr.u8(h.originalPitch);
        shdr.u8(0); // pitch correction
        shdr.u16(h.link);
        shdr.u16(h.type);
    }
    shdr.fixedName("EOS");
    for (int i = 0; i < 26; ++i) {
        shdr.u8(0);
    }

    const Bytes pdta = list("pdta", {
        chunk("phdr", phdr), chunk("pbag", pbag), chunk("pmod", pmod), chunk("pgen", pgen),
        chunk("inst", inst), chunk("ibag", ibag), chunk("imod", imod), chunk("igen", igen),
        chunk("shdr", shdr),
    });

    Bytes body;
    body.tag("sfbk");
    body.append(info);
    body.append(sdta);
    body.append(pdta);
    return chunk("RIFF", body).data;
}
}
