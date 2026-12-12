/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "patternindex.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "allegro.h"

namespace au::miditrack {
std::string patternIndexKey(const std::string& relativePath)
{
    std::string key = toLower(relativePath);
    std::replace(key.begin(), key.end(), '\\', '/');
    while (key.rfind("./", 0) == 0) {
        key.erase(0, 2);
    }
    return key;
}

std::map<std::string, PatternIndexEntry> parsePatternIndex(const QByteArray& json)
{
    std::map<std::string, PatternIndexEntry> result;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject() || doc.object().value("version").toInt() != 1) {
        return result;
    }
    for (const QJsonValue& value : doc.object().value("patterns").toArray()) {
        const QJsonObject o = value.toObject();
        const std::string file = o.value("file").toString().toStdString();
        if (file.empty()) {
            continue;
        }
        PatternIndexEntry e;
        e.role = o.value("role").toString().toStdString();
        for (const QJsonValue& tag : o.value("tags").toArray()) {
            if (tag.isString() && !tag.toString().isEmpty()) {
                e.tags.push_back(tag.toString().toStdString());
            }
        }
        e.bars = std::max(0, o.value("bars").toInt());
        e.beatsPerBar = std::clamp(o.value("beatsPerBar").toInt(4), 1, 32);
        e.source = o.value("source").toString().toStdString();
        const QJsonArray sound = o.value("sound").toArray();
        if (sound.size() == 2) {
            const int bank = sound.at(0).toInt(-1), program = sound.at(1).toInt(-1);
            if (bank >= 0 && bank <= 128 && program >= 0 && program <= 127) {
                e.soundBank = bank;
                e.soundProgram = program;
            }
        }
        result[patternIndexKey(file)] = std::move(e);
    }
    return result;
}

void applyPatternIndexEntry(MidiPattern& pattern, const PatternIndexEntry& entry)
{
    if (!entry.role.empty()) {
        pattern.role = entry.role;
    }
    pattern.tags = entry.tags;
    pattern.bars = entry.bars;
    pattern.beatsPerBar = entry.beatsPerBar;
    if (!entry.source.empty()) {
        pattern.source = entry.source;
    }
    pattern.soundBank = entry.soundBank;
    pattern.soundProgram = entry.soundProgram;
}

bool readPatternFileNotes(const std::string& path, std::vector<PatternNote>& notes, int& beatsPerBar)
{
    notes.clear();
    beatsPerBar = 4;
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    if (!file) {
        return false;
    }
    double offset = 0.0;
    auto seq = std::make_unique<Alg_seq>(file, true, &offset);
    if (seq->get_read_error() != alg_no_error) {
        return false;
    }
    seq->convert_to_beats();
    if (seq->time_sig.length() > 0) {
        const Alg_time_sig& sig = seq->time_sig[0];
        if (sig.num > 0 && sig.den > 0) {
            // beats are quarter notes: 6/8 has 3 of them per bar
            beatsPerBar = std::clamp(static_cast<int>(std::lround(sig.num * 4.0 / sig.den)), 1, 32);
        }
    }
    Alg_iterator iter(seq.get(), false);
    iter.begin();
    while (Alg_event_ptr event = iter.next()) {
        if (!event->is_note()) {
            continue;
        }
        auto* note = static_cast<Alg_note_ptr>(event);
        notes.push_back({ note->time, note->dur, std::clamp(static_cast<int>(note->pitch + 0.5), 0, 127),
                          std::clamp(static_cast<int>(note->loud + 0.5), 1, 127) });
    }
    iter.end();
    return true;
}
}
