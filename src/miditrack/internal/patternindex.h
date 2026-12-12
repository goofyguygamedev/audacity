/*
* Audacity: A Digital Audio Editor
*
* daw/main: the pattern library index (share/patterns/library.json, written by generate.py) and
* the facts of pattern files that aren't in one (user patterns).
*/
#pragma once

#include <map>
#include <string>
#include <vector>

#include <QByteArray>

#include "../midilibrarytypes.h"
#include "../patterntags.h"

namespace au::miditrack {
struct PatternIndexEntry {
    std::string role;
    std::vector<std::string> tags;
    int bars = 0;
    int beatsPerBar = 4;
    std::string source;
    int soundBank = -1;
    int soundProgram = -1;
};

//! The key of a pattern in an index: its path relative to the library folder, '/' separated, lower case
std::string patternIndexKey(const std::string& relativePath);

//! library.json -> entries by patternIndexKey. Unknown versions, junk and bad entries give nothing.
std::map<std::string, PatternIndexEntry> parsePatternIndex(const QByteArray& json);

void applyPatternIndexEntry(MidiPattern& pattern, const PatternIndexEntry& entry);

//! Reads a pattern file's notes (in beats) and its first time signature's beats per bar.
//! @return false if the file can't be read
bool readPatternFileNotes(const std::string& path, std::vector<PatternNote>& notes, int& beatsPerBar);
}
