/*
* Audacity: A Digital Audio Editor
*
* daw/main: pure helpers for the SoundFont and pattern libraries (unit-tested).
*/
#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace au::miditrack {
struct SoundFontFile {
    std::string name; //!< file name, e.g. "GeneralUser-GS.sf2"; what projects store for library SoundFonts
    std::string path; //!< absolute UTF-8 path
};

struct MidiPattern {
    std::string category; //!< sub-folder name, e.g. "Drums"
    std::string name;     //!< display name, from the file name
    std::string path;     //!< absolute UTF-8 path of the .mid file
};

inline std::string toLower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

inline bool isSoundFontFileName(const std::string& fileName)
{
    const std::string lower = toLower(fileName);
    auto endsWith = [&](const char* ext) {
        const std::string e(ext);
        return lower.size() > e.size() && lower.compare(lower.size() - e.size(), e.size(), e) == 0;
    };
    return endsWith(".sf2") || endsWith(".sf3");
}

//! The bundled SoundFonts, best general-purpose choice first
inline const std::vector<std::string>& preferredDefaultSoundFonts()
{
    static const std::vector<std::string> names {
        "GeneralUser-GS.sf2", "MuseScore_General.sf3", "FluidR3_GM.sf2", "TimGM6mb.sf2"
    };
    return names;
}

//! The chosen default if it is available, else the first preferred one found, else the first SoundFont
inline std::string chooseDefaultSoundFont(const std::vector<SoundFontFile>& available, const std::string& chosen)
{
    auto find = [&](const std::string& name) {
        return std::find_if(available.begin(), available.end(), [&](const SoundFontFile& f) {
            return toLower(f.name) == toLower(name) || f.path == name;
        });
    };
    if (!chosen.empty()) {
        if (auto it = find(chosen); it != available.end()) {
            return it->path;
        }
    }
    for (const std::string& name : preferredDefaultSoundFonts()) {
        if (auto it = find(name); it != available.end()) {
            return it->path;
        }
    }
    return available.empty() ? std::string() : available.front().path;
}

//! A track's stored SoundFont: empty = the default; a library file name; or an absolute path
inline std::string resolveSoundFont(const std::vector<SoundFontFile>& available, const std::string& stored,
                                    const std::string& defaultPath)
{
    if (stored.empty()) {
        return defaultPath;
    }
    for (const SoundFontFile& f : available) {
        if (toLower(f.name) == toLower(stored) || f.path == stored) {
            return f.path;
        }
    }
    return stored; // an absolute path to a file outside the library (may be missing)
}

//! "02-funk-groove.mid" -> "Funk groove"
inline std::string patternDisplayName(std::string fileName)
{
    const auto dot = fileName.find_last_of('.');
    if (dot != std::string::npos) {
        fileName.erase(dot);
    }
    size_t i = 0;
    while (i < fileName.size() && (std::isdigit(static_cast<unsigned char>(fileName[i])) || fileName[i] == '-' || fileName[i] == '_'
                                   || fileName[i] == ' ')) {
        ++i;
    }
    if (i < fileName.size()) {
        fileName.erase(0, i);
    }
    std::replace(fileName.begin(), fileName.end(), '-', ' ');
    std::replace(fileName.begin(), fileName.end(), '_', ' ');
    if (!fileName.empty()) {
        fileName[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(fileName[0])));
    }
    return fileName;
}
}
