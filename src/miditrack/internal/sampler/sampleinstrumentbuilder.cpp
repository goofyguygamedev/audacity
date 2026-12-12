/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "sampleinstrumentbuilder.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace au::miditrack::sampler {
namespace {
constexpr double PI = 3.14159265358979323846;

// ---- analysis

//! Envelope in dB, one value per `hop` frames, each the RMS of `window` frames from there
std::vector<double> envelopeDb(const std::vector<float>& mono, size_t hop, size_t window)
{
    std::vector<double> env;
    for (size_t start = 0; start < mono.size(); start += hop) {
        const size_t end = std::min(mono.size(), start + window);
        double sum = 0.0;
        for (size_t i = start; i < end; ++i) {
            sum += static_cast<double>(mono[i]) * mono[i];
        }
        const double rms = end > start ? std::sqrt(sum / static_cast<double>(end - start)) : 0.0;
        env.push_back(rms > 1e-9 ? 20.0 * std::log10(rms) : -180.0);
    }
    return env;
}

// ---- SF2 writing (SoundFont 2.04 spec)

enum Generator : uint16_t {
    GEN_START_OFFSET = 0,
    GEN_PAN = 17,
    GEN_ATTACK_VOL_ENV = 34,
    GEN_RELEASE_VOL_ENV = 38,
    GEN_INSTRUMENT = 41,
    GEN_KEY_RANGE = 43,
    GEN_START_COARSE_OFFSET = 4,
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

struct Gen {
    uint16_t oper;
    uint16_t amount;
};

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

class Sf2Writer
{
public:
    explicit Sf2Writer(double rate)
        : m_rate(static_cast<uint32_t>(std::lround(std::clamp(rate, 400.0, 384000.0)))) {}

    //! Adds sample data (one channel); returns its sample index
    uint16_t addSample(const std::string& name, const std::vector<float>& pcm, size_t from, size_t to, uint8_t pitch,
                       size_t loopFrom, size_t loopTo)
    {
        SampleHeader h;
        h.name = name;
        h.start = static_cast<uint32_t>(m_pcm.size());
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

    void link(uint16_t left, uint16_t right)
    {
        m_samples[left].type = LEFT_SAMPLE;
        m_samples[left].link = right;
        m_samples[right].type = RIGHT_SAMPLE;
        m_samples[right].link = left;
    }

    //! keyRange must come first and sampleID last; this adds them around `gens`
    void addZone(int keyLo, int keyHi, std::vector<Gen> gens, uint16_t sample)
    {
        std::vector<Gen> zone;
        zone.push_back({ GEN_KEY_RANGE, range(keyLo, keyHi) });
        zone.insert(zone.end(), gens.begin(), gens.end());
        zone.push_back({ GEN_SAMPLE_ID, sample });
        m_zones.push_back(std::move(zone));
    }

    std::vector<uint8_t> build(const std::string& name) const
    {
        // INFO
        Bytes ifil;
        ifil.u16(2);
        ifil.u16(1);
        const Bytes info = list("INFO", {
            chunk("ifil", ifil),
            textChunk("isng", "EMU8000"),
            textChunk("INAM", name),
            textChunk("ISFT", "Audacity (daw fork) sampler"),
            textChunk("ICMT", "Made from audio with Make MIDI instrument from audio"),
        });

        // sdta
        Bytes smpl;
        smpl.data.reserve(m_pcm.size() * 2);
        for (const int16_t s : m_pcm) {
            smpl.i16(s);
        }
        const Bytes sdta = list("sdta", { chunk("smpl", smpl) });

        // pdta: one preset -> one instrument
        Bytes phdr;
        phdr.fixedName(name);
        phdr.u16(0); // program
        phdr.u16(0); // bank
        phdr.u16(0); // bag index
        phdr.u32(0);
        phdr.u32(0);
        phdr.u32(0);
        phdr.fixedName("EOP");
        phdr.u16(0);
        phdr.u16(0);
        phdr.u16(1);
        phdr.u32(0);
        phdr.u32(0);
        phdr.u32(0);

        Bytes pbag;
        pbag.u16(0);
        pbag.u16(0);
        pbag.u16(1);
        pbag.u16(0);

        Bytes pmod;
        for (int i = 0; i < 10; ++i) {
            pmod.u8(0);
        }

        Bytes pgen;
        pgen.u16(GEN_INSTRUMENT);
        pgen.u16(0);
        pgen.u16(0);
        pgen.u16(0);

        Bytes inst;
        inst.fixedName(name);
        inst.u16(0);
        inst.fixedName("EOI");
        inst.u16(static_cast<uint16_t>(m_zones.size()));

        Bytes ibag;
        Bytes igen;
        uint16_t genIndex = 0;
        for (const auto& zone : m_zones) {
            ibag.u16(genIndex);
            ibag.u16(0);
            for (const Gen& g : zone) {
                igen.u16(g.oper);
                igen.u16(g.amount);
                ++genIndex;
            }
        }
        ibag.u16(genIndex);
        ibag.u16(0);
        igen.u16(0);
        igen.u16(0);

        Bytes imod;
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

private:
    uint32_t m_rate;
    std::vector<int16_t> m_pcm;
    std::vector<SampleHeader> m_samples;
    std::vector<std::vector<Gen> > m_zones;
};

//! Short fades at the ends of a slice, so it doesn't click where it was cut
void fadeEdges(std::vector<float>& pcm, size_t from, size_t to, double rate)
{
    const size_t length = to - from;
    const size_t fadeIn = std::min(length / 4, static_cast<size_t>(rate * 0.0005));
    const size_t fadeOut = std::min(length / 4, static_cast<size_t>(rate * 0.004));
    for (size_t i = 0; i < fadeIn; ++i) {
        pcm[from + i] *= static_cast<float>(i) / static_cast<float>(fadeIn);
    }
    for (size_t i = 0; i < fadeOut; ++i) {
        pcm[to - 1 - i] *= static_cast<float>(i) / static_cast<float>(fadeOut);
    }
}

//! Crossfades the end of the loop into what comes before its start, so the jump back is seamless
void crossfadeLoop(std::vector<float>& pcm, size_t loopStart, size_t loopEnd, double rate)
{
    const size_t xf = std::min({ static_cast<size_t>(rate * 0.05), (loopEnd - loopStart) / 2, loopStart });
    for (size_t n = 0; n < xf; ++n) {
        const double g = static_cast<double>(n + 1) / static_cast<double>(xf + 1);
        const double a = std::cos(g * PI / 2.0);
        const double b = std::sin(g * PI / 2.0);
        const size_t p = loopEnd - xf + n;
        pcm[p] = static_cast<float>(pcm[p] * a + pcm[loopStart - xf + n] * b);
    }
}

std::string channelName(const std::string& base, size_t channel, size_t channels)
{
    std::string n = base.substr(0, channels > 1 ? 17 : 19);
    if (channels > 1) {
        n += channel == 0 ? "_L" : "_R";
    }
    return n;
}
}

std::vector<float> mixToMono(const SampleAudio& audio)
{
    std::vector<float> mono(audio.frames(), 0.0f);
    if (audio.channels.empty()) {
        return mono;
    }
    const float gain = 1.0f / static_cast<float>(audio.channels.size());
    for (const auto& ch : audio.channels) {
        for (size_t i = 0; i < mono.size() && i < ch.size(); ++i) {
            mono[i] += ch[i] * gain;
        }
    }
    return mono;
}

SampleAudio prepareAudio(const SampleAudio& audio, const SampleInstrumentSettings& settings)
{
    SampleAudio out;
    out.rate = audio.rate;
    if (audio.channels.size() >= 2 && settings.stereo) {
        out.channels = { audio.channels[0], audio.channels[1] };
    } else {
        out.channels = { audio.channels.size() == 1 ? audio.channels[0] : mixToMono(audio) };
    }
    if (settings.normalize) {
        float peak = 0.0f;
        for (const auto& ch : out.channels) {
            for (const float s : ch) {
                peak = std::max(peak, std::abs(s));
            }
        }
        if (peak > 1e-6f) {
            const float gain = 0.891251f / peak; // -1 dB
            for (auto& ch : out.channels) {
                for (float& s : ch) {
                    s *= gain;
                }
            }
        }
    }
    const double gainDb = std::clamp(settings.gainDb, MIN_GAIN_DB, MAX_GAIN_DB);
    if (gainDb != 0.0) {
        const float gain = static_cast<float>(std::pow(10.0, gainDb / 20.0));
        for (auto& ch : out.channels) {
            for (float& s : ch) {
                s *= gain;
            }
        }
    }
    return out;
}

double peakDb(const SampleAudio& audio)
{
    float peak = 0.0f;
    for (const auto& ch : audio.channels) {
        for (const float s : ch) {
            peak = std::max(peak, std::abs(s));
        }
    }
    return peak > 1e-9f ? 20.0 * std::log10(static_cast<double>(peak)) : -200.0;
}

std::vector<size_t> detectTransients(const std::vector<float>& mono, double rate, double sensitivity)
{
    std::vector<size_t> onsets { 0 };
    if (mono.empty() || rate <= 0) {
        return onsets;
    }
    sensitivity = std::clamp(sensitivity, 0.0, 1.0);
    const size_t hop = std::max<size_t>(1, static_cast<size_t>(rate * 0.005));
    const std::vector<double> env = envelopeDb(mono, hop, hop * 2);
    const double loudest = *std::max_element(env.begin(), env.end());

    const double riseNeeded = 18.0 - 13.0 * sensitivity;          // dB over the last 20 ms
    const double floorDb = loudest - (30.0 + 30.0 * sensitivity);  // ignore the noise floor
    const size_t minGapHops = static_cast<size_t>((0.12 - 0.09 * sensitivity) / 0.005);
    const size_t lookBack = 4;

    bool anyOnset = false;
    size_t lastOnsetHop = 0;
    for (size_t i = 1; i < env.size(); ++i) {
        const size_t from = i >= lookBack ? i - lookBack : 0;
        size_t lowest = from;
        for (size_t j = from; j < i; ++j) {
            if (env[j] <= env[lowest]) { // the last quiet hop, right before the rise
                lowest = j;
            }
        }
        // A rise that ends here (the next hop isn't louder still), loud enough, far enough from the last
        const bool peakHere = i + 1 >= env.size() || env[i + 1] <= env[i] + 0.5;
        if (env[i] - env[lowest] >= riseNeeded && env[i] >= floorDb && peakHere && (!anyOnset || i - lastOnsetHop >= minGapHops)) {
            // The rise starts in the hop after the quietest one (hops overlap by half a window)
            const size_t frame = (lowest + 1) * hop;
            if (frame > onsets.back()) {
                // Only silence before the first attack: start the first slice there instead
                if (!anyOnset && std::all_of(env.begin(), env.begin() + static_cast<long>(lowest) + 1,
                                             [&](double db) { return db < floorDb; })) {
                    onsets.back() = frame;
                } else {
                    onsets.push_back(frame);
                }
            }
            anyOnset = true;
            lastOnsetHop = i;
        }
    }
    return onsets;
}

std::optional<double> detectPitch(const std::vector<float>& mono, double rate)
{
    if (rate <= 0 || mono.empty()) {
        return std::nullopt;
    }
    const size_t tauMin = std::max<size_t>(2, static_cast<size_t>(rate / 2000.0));
    size_t tauMax = static_cast<size_t>(rate / 40.0);
    size_t window = std::max(tauMax, static_cast<size_t>(rate * 0.03));
    if (mono.size() < window + tauMax) {
        tauMax = mono.size() / 3;
        window = mono.size() - tauMax;
        if (tauMax <= tauMin + 2) {
            return std::nullopt;
        }
    }

    // Analyse just after the loudest moment, past the attack
    const size_t hop = std::max<size_t>(1, static_cast<size_t>(rate * 0.01));
    const std::vector<double> env = envelopeDb(mono, hop, hop);
    const size_t loudestHop = static_cast<size_t>(std::max_element(env.begin(), env.end()) - env.begin());
    size_t start = loudestHop * hop + static_cast<size_t>(rate * 0.02);
    start = std::min(start, mono.size() - window - tauMax);

    std::vector<double> diff(tauMax + 1, 0.0);
    for (size_t tau = 1; tau <= tauMax; ++tau) {
        double sum = 0.0;
        for (size_t j = 0; j < window; ++j) {
            const double d = static_cast<double>(mono[start + j]) - mono[start + j + tau];
            sum += d * d;
        }
        diff[tau] = sum;
    }
    // Cumulative mean normalised difference (YIN)
    std::vector<double> cmnd(tauMax + 1, 1.0);
    double running = 0.0;
    for (size_t tau = 1; tau <= tauMax; ++tau) {
        running += diff[tau];
        cmnd[tau] = running > 0 ? diff[tau] * static_cast<double>(tau) / running : 1.0;
    }

    size_t best = 0;
    for (size_t tau = tauMin; tau <= tauMax; ++tau) {
        if (cmnd[tau] < 0.15) {
            while (tau + 1 <= tauMax && cmnd[tau + 1] < cmnd[tau]) {
                ++tau;
            }
            best = tau;
            break;
        }
    }
    if (best == 0) {
        // No clear dip: take the deepest one if it is still fairly periodic
        best = tauMin;
        for (size_t tau = tauMin; tau <= tauMax; ++tau) {
            if (cmnd[tau] < cmnd[best]) {
                best = tau;
            }
        }
        if (cmnd[best] > 0.3) {
            return std::nullopt;
        }
    }
    double tau = static_cast<double>(best);
    if (best > 1 && best < tauMax) {
        const double a = cmnd[best - 1], b = cmnd[best], c = cmnd[best + 1];
        const double denom = a - 2.0 * b + c;
        if (std::abs(denom) > 1e-12) {
            tau += 0.5 * (a - c) / denom;
        }
    }
    return rate / tau;
}

int frequencyToKey(double hz)
{
    if (hz <= 0) {
        return 60;
    }
    return std::clamp(static_cast<int>(std::lround(69.0 + 12.0 * std::log2(hz / 440.0))), 0, 127);
}

int chooseRootKey(const SampleAudio& audio, const SampleInstrumentSettings& settings, bool* detected)
{
    if (detected) {
        *detected = false;
    }
    if (settings.rootKey >= 0) {
        return std::clamp(settings.rootKey, 0, 127);
    }
    if (const auto hz = detectPitch(mixToMono(audio), audio.rate)) {
        if (detected) {
            *detected = true;
        }
        return frequencyToKey(*hz);
    }
    return 60;
}

std::vector<size_t> sliceStarts(const SampleAudio& audio, const SampleInstrumentSettings& settings)
{
    const size_t frames = audio.frames();
    const int keys = std::clamp(128 - std::clamp(settings.firstKey, 0, 127), MIN_SLICES, MAX_SLICES);
    std::vector<size_t> starts;
    if (frames == 0) {
        return starts;
    }
    switch (settings.sliceMethod) {
    case SliceMethod::EqualParts: {
        const int count = std::clamp(settings.sliceCount, MIN_SLICES, keys);
        for (int i = 0; i < count; ++i) {
            const size_t s = static_cast<size_t>(static_cast<double>(frames) * i / count);
            if (starts.empty() || s > starts.back()) {
                starts.push_back(s);
            }
        }
        break;
    }
    case SliceMethod::BeatGrid: {
        const double tempo = settings.tempo > 0 ? settings.tempo : 120.0;
        const double seconds = std::max(0.01, settings.gridBeats * 60.0 / tempo);
        const double step = seconds * audio.rate;
        for (double s = 0; s < static_cast<double>(frames) && static_cast<int>(starts.size()) < keys; s += step) {
            starts.push_back(static_cast<size_t>(s));
        }
        break;
    }
    case SliceMethod::Transients:
        starts = detectTransients(mixToMono(audio), audio.rate, settings.sensitivity);
        if (static_cast<int>(starts.size()) > keys) {
            starts.resize(static_cast<size_t>(keys));
        }
        break;
    }
    // Drop slices too short to hear (< 5 ms)
    const size_t minLength = std::max<size_t>(1, static_cast<size_t>(audio.rate * 0.005));
    std::vector<size_t> kept;
    for (size_t i = 0; i < starts.size(); ++i) {
        const size_t end = i + 1 < starts.size() ? starts[i + 1] : frames;
        if (end - starts[i] >= minLength || kept.empty()) {
            kept.push_back(starts[i]);
        }
    }
    return kept;
}

BuildResult buildInstrument(const SampleAudio& source, const SampleInstrumentSettings& settings)
{
    BuildResult result;
    if (source.frames() < 16 || source.rate <= 0) {
        result.error = "The sampled range has no audio.";
        return result;
    }
    if (source.seconds() > MAX_SAMPLE_SECONDS + 0.5) {
        result.error = "The sampled range is too long.";
        return result;
    }

    SampleAudio audio = prepareAudio(source, settings);
    const size_t frames = audio.frames();
    const size_t channels = audio.channels.size();
    const std::string name = settings.name.empty() ? std::string("Sample") : settings.name;
    Sf2Writer writer(audio.rate);

    const bool oneShot = settings.mode == SampleMode::Sliced && settings.oneShot;
    const int16_t release = oneShot ? 8000 : timecents(settings.releaseSeconds);

    auto panFor = [channels](size_t ch) -> uint16_t {
        return channels > 1 ? signedAmount(ch == 0 ? -500 : 500) : 0;
    };

    // Adds one zone per channel for samples `ids` (one per channel), linking stereo pairs
    auto addZones = [&](int keyLo, int keyHi, const std::vector<uint16_t>& ids, std::vector<Gen> gens) {
        if (ids.size() == 2) {
            writer.link(ids[0], ids[1]);
        }
        for (size_t ch = 0; ch < ids.size(); ++ch) {
            std::vector<Gen> g = gens;
            if (channels > 1) {
                g.push_back({ GEN_PAN, panFor(ch) });
            }
            writer.addZone(keyLo, keyHi, g, ids[ch]);
        }
    };

    if (settings.mode == SampleMode::Pitched) {
        bool detected = false;
        result.rootKey = chooseRootKey(audio, settings, &detected);
        result.rootDetected = detected;

        size_t loopStart = 0;
        size_t loopEnd = frames;
        const size_t minLoop = static_cast<size_t>(audio.rate * 0.02);
        const bool loop = settings.loop && frames > minLoop * 2;
        if (loop) {
            loopStart = std::min(static_cast<size_t>(std::clamp(settings.loopStart, 0.0, 1.0) * frames), frames - minLoop);
            for (auto& ch : audio.channels) {
                crossfadeLoop(ch, loopStart, loopEnd, audio.rate);
            }
        } else {
            for (auto& ch : audio.channels) {
                fadeEdges(ch, 0, frames, audio.rate);
            }
        }

        std::vector<uint16_t> ids;
        for (size_t ch = 0; ch < channels; ++ch) {
            ids.push_back(writer.addSample(channelName(name, ch, channels), audio.channels[ch], 0, frames,
                                           static_cast<uint8_t>(result.rootKey), loopStart, loopEnd));
        }
        std::vector<Gen> gens {
            { GEN_RELEASE_VOL_ENV, static_cast<uint16_t>(release) },
            { GEN_SAMPLE_MODES, static_cast<uint16_t>(loop ? 1 : 0) },
            { GEN_OVERRIDING_ROOT_KEY, static_cast<uint16_t>(result.rootKey) },
        };
        addZones(0, 127, ids, gens);
    } else {
        result.slices = sliceStarts(audio, settings);
        const int firstKey = std::clamp(settings.firstKey, 0, 127);

        if (settings.sliceEnd == SliceEnd::EndOfSound) {
            // One sample; each key starts it further in (start offset generators)
            for (auto& ch : audio.channels) {
                fadeEdges(ch, 0, frames, audio.rate);
            }
            std::vector<uint16_t> ids;
            for (size_t ch = 0; ch < channels; ++ch) {
                ids.push_back(writer.addSample(channelName(name, ch, channels), audio.channels[ch], 0, frames,
                                               static_cast<uint8_t>(firstKey), 0, frames));
            }
            for (size_t i = 0; i < result.slices.size(); ++i) {
                const int key = firstKey + static_cast<int>(i);
                const size_t offset = result.slices[i];
                std::vector<Gen> gens {
                    { GEN_START_OFFSET, signedAmount(static_cast<int>(offset % 32768)) },
                    { GEN_START_COARSE_OFFSET, signedAmount(static_cast<int>(offset / 32768)) },
                    { GEN_ATTACK_VOL_ENV, static_cast<uint16_t>(timecents(0.001)) },
                    { GEN_RELEASE_VOL_ENV, static_cast<uint16_t>(release) },
                    { GEN_EXCLUSIVE_CLASS, static_cast<uint16_t>(std::min<size_t>(i + 1, 127)) },
                    { GEN_OVERRIDING_ROOT_KEY, static_cast<uint16_t>(key) },
                };
                addZones(key, key, ids, gens);
            }
        } else {
            // One sample per slice, cut where the next one starts
            for (size_t i = 0; i < result.slices.size(); ++i) {
                const int key = firstKey + static_cast<int>(i);
                const size_t from = result.slices[i];
                const size_t to = i + 1 < result.slices.size() ? result.slices[i + 1] : frames;
                std::vector<uint16_t> ids;
                for (size_t ch = 0; ch < channels; ++ch) {
                    fadeEdges(audio.channels[ch], from, to, audio.rate);
                    const std::string sliceName = name.substr(0, 12) + "_" + std::to_string(i + 1);
                    ids.push_back(writer.addSample(channelName(sliceName, ch, channels), audio.channels[ch], from, to,
                                                   static_cast<uint8_t>(key), 0, to - from));
                }
                std::vector<Gen> gens {
                    { GEN_RELEASE_VOL_ENV, static_cast<uint16_t>(release) },
                    { GEN_EXCLUSIVE_CLASS, static_cast<uint16_t>(std::min<size_t>(i + 1, 127)) },
                    { GEN_OVERRIDING_ROOT_KEY, static_cast<uint16_t>(key) },
                };
                addZones(key, key, ids, gens);
            }
        }
    }

    result.sf2 = writer.build(name);
    return result;
}
}
