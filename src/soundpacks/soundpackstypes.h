/*
* Audacity: A Digital Audio Editor
*
* daw/main: optional sound packs (SoundFonts the user chooses to download; ADR-0022)
*/
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <QByteArray>

namespace au::soundpacks {
//! One downloadable SoundFont, as listed in <app data>/soundpacks/catalog.json
struct SoundPack {
    std::string id;          //!< "generaluser-gs"
    std::string name;        //!< "GeneralUser GS"
    std::string category;    //!< "Complete instrument sets"
    std::string description;
    std::string author;
    std::string license;     //!< "CC0 1.0", "CC BY 3.0", ...
    std::string licenseUrl;
    std::string homepage;
    std::string attribution; //!< written next to the file as <file>.license.txt
    std::string file;        //!< the file name it is saved as ("GeneralUser-GS.sf2")
    std::string url;         //!< where it is downloaded from (https only)
    std::string sha256;      //!< lower-case hex of the file
    int64_t size = 0;        //!< bytes
    std::vector<std::string> highlights; //!< a few instrument names, shown under the description
};

enum class SoundPackStatus {
    Available,   //!< not on this computer
    Downloading,
    Installed,   //!< in the user's SoundFonts folder (can be removed)
    BuiltIn,     //!< shipped in the app's own soundfonts folder
    Failed,      //!< the last download failed (error says why); can be tried again
};

struct SoundPackState {
    SoundPackStatus status = SoundPackStatus::Available;
    int64_t received = 0;
    int64_t total = 0;
    std::string error;
};

//! The packs in a catalogue. Entries missing an id, name, file, https url, sha256 or size, with a file
//! name that isn't a plain .sf2/.sf3 name, or repeating an id or file are dropped (`skipped` counts them).
//! Unknown versions give no packs.
std::vector<SoundPack> parseSoundPackCatalog(const QByteArray& json, int* skipped = nullptr);

//! A plain file name ending in .sf2 or .sf3: no folders, no "..", nothing odd
bool isSafeSoundPackFileName(const std::string& name);

//! The licence note saved next to a pack
std::string soundPackLicenseText(const SoundPack& pack);
}
