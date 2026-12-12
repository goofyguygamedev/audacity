/*
* Audacity: A Digital Audio Editor
*
* daw/main: adding and previewing preset patterns, shared by the MIDI header and the Library panel
*/
#pragma once

#include "framework/global/modularity/ioc.h"

#include "context/iglobalcontext.h"

#include "../imidilibrary.h"
#include "../imiditracknotes.h"
#include "../ipatternactions.h"

namespace au::miditrack {
class PatternActions : public IPatternActions, public muse::Contextable
{
    muse::GlobalInject<IMidiLibrary> midiLibrary;
    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<IMidiTrackNotes> midiTrackNotes{ this };

public:
    explicit PatternActions(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    muse::Ret insertPattern(trackedit::TrackId trackId, const MidiPattern& pattern, double atTime) override;
    bool startPreview(trackedit::TrackId trackId, const MidiPattern& pattern) override;
    void stopPreview() override;
    void preparePreview(trackedit::TrackId trackId) override;
    bool startSoundPreview(const std::string& soundFontPath, int bank, int program) override;
    void prepareSoundPreview(const std::string& soundFontPath) override;
    std::string previewingPattern() const override;
    muse::async::Notification previewChanged() const override;

    void requestLibraryGenre(const std::string& genre) override;
    std::optional<std::string> takeLibraryGenreRequest() override;
    muse::async::Notification libraryGenreRequested() const override;

private:
    int transposeFor(trackedit::TrackId trackId) const;
    bool soundIsPicked(trackedit::TrackId trackId) const;
    bool playsSample(trackedit::TrackId trackId) const;
    std::string previewSoundFont(trackedit::TrackId trackId) const;

    std::string m_previewing;
    muse::async::Notification m_previewChanged;
    std::optional<std::string> m_libraryGenreRequest;
    muse::async::Notification m_libraryGenreRequested;
};
}
