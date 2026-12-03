/*
* Audacity: A Digital Audio Editor
*
* daw/main: the sounds (SoundFonts) and preset patterns available to MIDI tracks.
* Built-in content lives in <app data>/soundfonts and <app data>/patterns; the user's own in
* <user data>/SoundFonts and <user data>/Patterns (sub-folders become pattern categories).
*/
#pragma once

#include <vector>

#include "framework/global/async/notification.h"
#include "framework/global/io/path.h"
#include "framework/global/modularity/imoduleinterface.h"
#include "framework/global/types/ret.h"

#include "midilibrarytypes.h"

namespace au::miditrack {
struct SoundFontInstrument {
    int bank = 0;    //!< 128 = drum kits
    int program = 0;
    std::string name;
};

class IMidiLibrary : MODULE_GLOBAL_INTERFACE
{
    INTERFACE_ID(IMidiLibrary)
public:
    virtual ~IMidiLibrary() = default;

    virtual std::vector<SoundFontFile> soundFonts() const = 0;
    virtual muse::async::Notification soundFontsChanged() const = 0;

    //! Absolute path of the SoundFont new and default MIDI tracks use; empty if none is installed
    virtual std::string defaultSoundFont() const = 0;
    //! Remember a library file name or an absolute path as the default
    virtual void setDefaultSoundFont(const std::string& nameOrPath) = 0;

    //! What a track's stored SoundFont (empty / library file name / path) means as a file path
    virtual std::string resolveSoundFont(const std::string& stored) const = 0;
    //! What to store for a SoundFont file: its library name if it's in the library, else the path
    virtual std::string storedNameFor(const std::string& path) const = 0;

    //! The instruments in a SoundFont (loads it on first use)
    virtual std::vector<SoundFontInstrument> instruments(const std::string& path) const = 0;

    //! Copy a SoundFont into the user's SoundFont folder so it shows up in every project
    virtual muse::Ret importSoundFont(const muse::io::path_t& file) = 0;

    virtual std::vector<MidiPattern> patterns() const = 0;

    virtual muse::io::path_t userSoundFontsDir() const = 0;
    virtual muse::io::path_t userPatternsDir() const = 0;
};
}
