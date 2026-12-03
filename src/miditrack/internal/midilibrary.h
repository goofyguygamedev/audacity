/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#pragma once

#include "framework/global/async/asyncable.h"
#include "framework/global/iglobalconfiguration.h"
#include "framework/global/modularity/ioc.h"

#include "../imidilibrary.h"

namespace au::miditrack {
class MidiLibrary : public IMidiLibrary, public muse::async::Asyncable
{
    muse::GlobalInject<muse::IGlobalConfiguration> globalConfiguration;

public:
    void init();

    std::vector<SoundFontFile> soundFonts() const override;
    muse::async::Notification soundFontsChanged() const override;

    std::string defaultSoundFont() const override;
    void setDefaultSoundFont(const std::string& nameOrPath) override;

    std::string resolveSoundFont(const std::string& stored) const override;
    std::string storedNameFor(const std::string& path) const override;

    std::vector<SoundFontInstrument> instruments(const std::string& path) const override;

    muse::Ret importSoundFont(const muse::io::path_t& file) override;

    std::vector<MidiPattern> patterns() const override;

    muse::io::path_t userSoundFontsDir() const override;
    muse::io::path_t userPatternsDir() const override;

private:
    void rescan();
    std::vector<muse::io::path_t> soundFontDirs() const;
    std::vector<muse::io::path_t> patternDirs() const;

    std::vector<SoundFontFile> m_soundFonts;
    muse::async::Notification m_soundFontsChanged;
};
}
