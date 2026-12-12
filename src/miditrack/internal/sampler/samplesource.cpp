/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "samplesource.h"

#include <algorithm>
#include <cstring>

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

namespace au::miditrack::sampler {
namespace {
void put16(std::vector<uint8_t>& out, uint32_t v)
{
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void put32(std::vector<uint8_t>& out, uint32_t v)
{
    put16(out, v & 0xFFFF);
    put16(out, v >> 16);
}

void putTag(std::vector<uint8_t>& out, const char* tag)
{
    out.insert(out.end(), tag, tag + 4);
}

uint32_t get16(const uint8_t* p) { return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8); }
uint32_t get32(const uint8_t* p) { return get16(p) | (get16(p + 2) << 16); }

constexpr int SETTINGS_VERSION = 1;
}

std::vector<uint8_t> encodeWav(const SampleAudio& audio)
{
    const uint32_t channels = static_cast<uint32_t>(std::clamp<size_t>(audio.channels.size(), 1, 2));
    const size_t frames = audio.frames();
    const uint32_t rate = static_cast<uint32_t>(std::max(1.0, audio.rate));
    const uint32_t dataBytes = static_cast<uint32_t>(frames * channels * 4);

    std::vector<uint8_t> out;
    out.reserve(44 + dataBytes);
    putTag(out, "RIFF");
    put32(out, 36 + dataBytes);
    putTag(out, "WAVE");
    putTag(out, "fmt ");
    put32(out, 16);
    put16(out, 3); // IEEE float
    put16(out, channels);
    put32(out, rate);
    put32(out, rate * channels * 4);
    put16(out, channels * 4);
    put16(out, 32);
    putTag(out, "data");
    put32(out, dataBytes);
    for (size_t i = 0; i < frames; ++i) {
        for (uint32_t ch = 0; ch < channels; ++ch) {
            const float v = audio.channels.empty() ? 0.0f : audio.channels[std::min<size_t>(ch, audio.channels.size() - 1)][i];
            uint32_t bits = 0;
            std::memcpy(&bits, &v, 4);
            put32(out, bits);
        }
    }
    return out;
}

SampleAudio decodeWav(const std::vector<uint8_t>& bytes)
{
    SampleAudio audio;
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        return audio;
    }
    uint32_t format = 0;
    uint32_t channels = 0;
    uint32_t bits = 0;
    uint32_t rate = 0;
    size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        const uint8_t* chunk = bytes.data() + pos;
        const size_t size = get32(chunk + 4);
        const size_t body = pos + 8;
        if (body + size > bytes.size()) {
            break;
        }
        if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
            format = get16(bytes.data() + body);
            channels = get16(bytes.data() + body + 2);
            rate = get32(bytes.data() + body + 4);
            bits = get16(bytes.data() + body + 14);
            if (format == 0xFFFE && size >= 26) { // WAVE_FORMAT_EXTENSIBLE: the sub-format's first word
                format = get16(bytes.data() + body + 24);
            }
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            const bool ok = channels >= 1 && channels <= 2 && rate > 0
                            && ((format == 1 && (bits == 16 || bits == 24 || bits == 32)) || (format == 3 && bits == 32));
            if (!ok) {
                return audio;
            }
            const size_t bytesPerSample = bits / 8;
            const size_t frames = size / (bytesPerSample * channels);
            audio.rate = rate;
            audio.channels.assign(channels, std::vector<float>(frames, 0.0f));
            const uint8_t* p = bytes.data() + body;
            for (size_t i = 0; i < frames; ++i) {
                for (uint32_t ch = 0; ch < channels; ++ch, p += bytesPerSample) {
                    float v = 0.0f;
                    if (format == 3) {
                        const uint32_t u = get32(p);
                        std::memcpy(&v, &u, 4);
                    } else if (bits == 16) {
                        v = static_cast<int16_t>(get16(p)) / 32768.0f;
                    } else if (bits == 24) {
                        const int32_t s = static_cast<int32_t>((get16(p) | (static_cast<uint32_t>(p[2]) << 16)) << 8) >> 8;
                        v = s / 8388608.0f;
                    } else {
                        v = static_cast<float>(static_cast<int32_t>(get32(p)) / 2147483648.0);
                    }
                    audio.channels[ch][i] = v;
                }
            }
            return audio;
        }
        pos = body + size + (size & 1);
    }
    return audio;
}

std::string settingsToJson(const SampleInstrumentSettings& s)
{
    QJsonObject o;
    o["version"] = SETTINGS_VERSION;
    o["name"] = QString::fromStdString(s.name);
    o["category"] = QString::fromStdString(s.category);
    o["mode"] = static_cast<int>(s.mode);
    o["rootKey"] = s.rootKey;
    o["loop"] = s.loop;
    o["loopStart"] = s.loopStart;
    o["sliceMethod"] = static_cast<int>(s.sliceMethod);
    o["sliceCount"] = s.sliceCount;
    o["gridBeats"] = s.gridBeats;
    o["tempo"] = s.tempo;
    o["sensitivity"] = s.sensitivity;
    o["firstKey"] = s.firstKey;
    o["sliceEnd"] = static_cast<int>(s.sliceEnd);
    o["oneShot"] = s.oneShot;
    o["release"] = s.releaseSeconds;
    o["normalize"] = s.normalize;
    o["gainDb"] = s.gainDb;
    o["stereo"] = s.stereo;
    return QJsonDocument(o).toJson(QJsonDocument::Indented).toStdString();
}

std::optional<SampleInstrumentSettings> settingsFromJson(const std::string& json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(json));
    if (!doc.isObject()) {
        return std::nullopt;
    }
    const QJsonObject o = doc.object();
    if (o["version"].toInt() < 1) {
        return std::nullopt;
    }
    SampleInstrumentSettings s; // missing fields keep their defaults
    s.name = o["name"].toString(QString::fromStdString(s.name)).toStdString();
    s.category = o["category"].toString().toStdString();
    s.mode = o["mode"].toInt() == static_cast<int>(SampleMode::Sliced) ? SampleMode::Sliced : SampleMode::Pitched;
    s.rootKey = std::clamp(o["rootKey"].toInt(s.rootKey), -1, 127);
    s.loop = o["loop"].toBool(s.loop);
    s.loopStart = std::clamp(o["loopStart"].toDouble(s.loopStart), 0.0, 0.95);
    s.sliceMethod = static_cast<SliceMethod>(std::clamp(o["sliceMethod"].toInt(0), 0, 2));
    s.sliceCount = std::clamp(o["sliceCount"].toInt(s.sliceCount), MIN_SLICES, MAX_SLICES);
    s.gridBeats = std::max(1.0 / 16.0, o["gridBeats"].toDouble(s.gridBeats));
    s.tempo = std::clamp(o["tempo"].toDouble(s.tempo), 1.0, 999.0);
    s.sensitivity = std::clamp(o["sensitivity"].toDouble(s.sensitivity), 0.0, 1.0);
    s.firstKey = std::clamp(o["firstKey"].toInt(s.firstKey), 0, 127);
    s.sliceEnd = o["sliceEnd"].toInt() == static_cast<int>(SliceEnd::EndOfSound) ? SliceEnd::EndOfSound : SliceEnd::NextSlice;
    s.oneShot = o["oneShot"].toBool(s.oneShot);
    s.releaseSeconds = std::clamp(o["release"].toDouble(s.releaseSeconds), 0.0, 10.0);
    s.normalize = o["normalize"].toBool(s.normalize);
    s.gainDb = std::clamp(o["gainDb"].toDouble(s.gainDb), MIN_GAIN_DB, MAX_GAIN_DB);
    s.stereo = o["stereo"].toBool(s.stereo);
    return s;
}
}
