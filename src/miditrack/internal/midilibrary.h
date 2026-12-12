/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#pragma once

#include <map>

#include <QDateTime>
#include <QString>

#include "framework/global/async/asyncable.h"
#include "framework/global/iglobalconfiguration.h"
#include "framework/global/modularity/ioc.h"

#include "../imidilibrary.h"
#include "patternindex.h"

namespace au::miditrack {
class MidiLibrary : public IMidiLibrary, public muse::async::Asyncable
{
    muse::GlobalInject<muse::IGlobalConfiguration> globalConfiguration;

public:
    void init();

    std::vector<SoundFontFile> soundFonts() const override;
    muse::async::Notification soundFontsChanged() const override;
    void rescanSoundFonts() override;

    std::string defaultSoundFont() const override;
    void setDefaultSoundFont(const std::string& nameOrPath) override;

    std::string resolveSoundFont(const std::string& stored) const override;
    std::string storedNameFor(const std::string& path) const override;

    std::vector<SoundFontInstrument> instruments(const std::string& path) const override;

    muse::Ret importSoundFont(const muse::io::path_t& file) override;

    std::vector<MidiPattern> patterns() const override;

    muse::io::path_t userSoundFontsDir() const override;
    muse::io::path_t userPatternsDir() const override;

    std::vector<SampledInstrument> sampledInstruments() const override;
    std::vector<std::string> customSampleCategories() const override;
    muse::RetVal<std::string> saveSampledInstrument(const std::string& category, const std::string& name,
                                                   const SampledInstrumentFiles& files, const std::string& replacePath = {}) override;
    muse::RetVal<std::string> moveSampledInstrument(const std::string& path, const std::string& category,
                                                   const std::string& name) override;
    muse::Ret deleteSampledInstrument(const std::string& path) override;
    SampledInstrumentFiles sampledInstrumentSource(const std::string& path) const override;
    std::optional<SampledInstrument> sampledInstrument(const std::string& path) const override;
    muse::io::path_t userSampledInstrumentsDir() const override;

private:
    void rescan();
    void rescanSampledInstruments();
    //! Moves: old relative path (under Sampled Instruments) -> new one
    std::map<std::string, std::string> readMoves() const;
    void writeMoves(const std::map<std::string, std::string>& moves) const;
    //! A free "<folder>/<base>[ n].sf2", not a remembered old place either; `except` counts as free
    QString uniqueSampledPath(const QString& folderName, const QString& baseName, const QString& except = {}) const;
    std::vector<muse::io::path_t> soundFontDirs() const;
    std::vector<muse::io::path_t> patternDirs() const;
    //! A pattern folder's library.json (re-read when it changes); empty if there is none
    const std::map<std::string, PatternIndexEntry>& patternIndex(const QString& root) const;
    //! Role, tags and length of a pattern file that isn't in an index (cached until the file changes)
    void inferPatternFacts(MidiPattern& pattern) const;

    std::vector<SoundFontFile> m_soundFonts;
    std::vector<SampledInstrument> m_sampled;
    std::vector<std::string> m_customCategories;
    muse::async::Notification m_soundFontsChanged;

    struct CachedIndex {
        QDateTime modified;
        std::map<std::string, PatternIndexEntry> entries;
    };
    mutable std::map<QString, CachedIndex> m_patternIndexes;
    struct CachedFacts {
        QDateTime modified;
        PatternFacts facts;
        int beatsPerBar = 4;
    };
    mutable std::map<std::string, CachedFacts> m_patternFacts;
};
}
