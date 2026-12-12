/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator for the open project (ADR-0023)
*/
#pragma once

#include <map>
#include <string>
#include <vector>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/interactive/iinteractive.h"

#include "context/iglobalcontext.h"
#include "trackedit/iprojecthistory.h"
#include "trackedit/iselectioncontroller.h"
#include "trackedit/internal/itracknavigationcontroller.h"

#include "miditrack/imidilibrary.h"
#include "miditrack/imiditracknotes.h"
#include "miditrack/ipatternactions.h"

#include "../isonggenerator.h"
#include "../songplanner.h"

namespace au::songgen {
class SongGenerator : public ISongGenerator, public muse::async::Asyncable, public muse::Contextable
{
    muse::GlobalInject<miditrack::IMidiLibrary> midiLibrary;
    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<trackedit::IProjectHistory> projectHistory{ this };
    muse::ContextInject<trackedit::ISelectionController> selectionController{ this };
    muse::ContextInject<trackedit::ITrackNavigationController> trackNavigationController{ this };
    muse::ContextInject<miditrack::IMidiTrackNotes> midiTrackNotes{ this };
    muse::ContextInject<miditrack::IPatternActions> patternActions{ this };
    muse::ContextInject<muse::IInteractive> interactive{ this };

public:
    explicit SongGenerator(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    std::vector<std::string> genres() const override;
    ProjectMusic projectMusic() const override;
    SongPlan plan(const SongOptions& options) const override;
    muse::Ret create(const SongPlan& plan, const SongOptions& options, bool replaceLast) override;
    muse::Ret createTrueRandom() override;
    bool canReplaceLast() const override;
    std::string lastTitle() const override;
    muse::async::Notification lastChanged() const override;
    uint64_t newSeed() override;

private:
    std::vector<miditrack::MidiPattern> library() const;
    InstrumentNamer namer() const;
    void addSectionLabels(const SongPlan& plan, double startTime);

    mutable std::map<std::string, std::map<std::pair<int, int>, std::string> > m_presetNames; //!< per SoundFont path
    uint64_t m_seedCounter = 0;

    const void* m_lastProject = nullptr;
    size_t m_lastStateIndex = 0;
    std::string m_lastTitle;
    muse::async::Notification m_lastChanged;
};
}
