/*
* Audacity: A Digital Audio Editor
*
* daw/main: the sounds (SoundFonts) and preset patterns available to MIDI tracks.
* Built-in content lives in <app data>/soundfonts and <app data>/patterns; the user's own in
* <user data>/SoundFonts and <user data>/Patterns (<Genre>/<Kind> sub-folders become pattern categories).
*/
#pragma once

#include <vector>

#include "framework/global/async/notification.h"
#include "framework/global/io/path.h"
#include "framework/global/modularity/imoduleinterface.h"
#include "framework/global/types/ret.h"
#include "framework/global/types/retval.h"

#include "midilibrarytypes.h"
#include "samplertypes.h"

namespace au::miditrack {
class IMidiLibrary : MODULE_GLOBAL_INTERFACE
{
    INTERFACE_ID(IMidiLibrary)
public:
    virtual ~IMidiLibrary() = default;

    virtual std::vector<SoundFontFile> soundFonts() const = 0;
    virtual muse::async::Notification soundFontsChanged() const = 0;
    //! daw/main: look for SoundFonts again (a sound pack was installed or removed)
    virtual void rescanSoundFonts() = 0;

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

    // Instruments made from audio ("Make MIDI instrument from audio"), one .sf2 each in
    // <user data>/Sampled Instruments/<category>/. Changes are announced by soundFontsChanged().

    //! Sorted by category, then name
    virtual std::vector<SampledInstrument> sampledInstruments() const = 0;
    //! The category folders that exist and aren't premade ones (see sampleCategoryFolders)
    virtual std::vector<std::string> customSampleCategories() const = 0;
    //! Saves an instrument in a category folder (made if needed); a name that is taken gets " 2", " 3"…
    //! With `replacePath` (an existing instrument) it is overwritten in place, or moved first if the
    //! category or name changed, so projects that use it play the new sound.
    //! @return the path of the .sf2
    virtual muse::RetVal<std::string> saveSampledInstrument(const std::string& category, const std::string& name,
                                                           const SampledInstrumentFiles& files,
                                                           const std::string& replacePath = {}) = 0;
    //! Renames and/or moves an instrument (with its source files). Projects that use the old place
    //! still find it (the library remembers the move). @return the new path
    virtual muse::RetVal<std::string> moveSampledInstrument(const std::string& path, const std::string& category,
                                                           const std::string& name) = 0;
    //! Deletes the instrument and its source files; tracks that use it become silent
    virtual muse::Ret deleteSampledInstrument(const std::string& path) = 0;
    //! What it was made from (sf2 left empty); empty source if it wasn't saved
    virtual SampledInstrumentFiles sampledInstrumentSource(const std::string& path) const = 0;
    //! The sampled instrument at this path (a resolved SoundFont path), if it is one
    virtual std::optional<SampledInstrument> sampledInstrument(const std::string& path) const = 0;
    virtual muse::io::path_t userSampledInstrumentsDir() const = 0;
};
}
