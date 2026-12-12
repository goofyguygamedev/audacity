/*
* Audacity: A Digital Audio Editor
*
* daw/main: handles the MIDI track commands for one project context.
*/
#pragma once

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/rcommand/commandable.h"
#include "framework/rcommand/icommanddispatcher.h"
#include "framework/interactive/iinteractive.h"

#include "context/iglobalcontext.h"
#include "trackedit/iprojecthistory.h"
#include "trackedit/iselectioncontroller.h"
#include "trackedit/internal/itracknavigationcontroller.h"

#include "../imiditracknotes.h"

namespace au::miditrack {
class MidiTrackController : public muse::rcommand::Commandable, public muse::async::Asyncable, public muse::Contextable
{
    muse::ContextInject<muse::rcommand::ICommandDispatcher> commandDispatcher{ this };
    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<trackedit::IProjectHistory> projectHistory{ this };
    muse::ContextInject<trackedit::ISelectionController> selectionController{ this };
    muse::ContextInject<trackedit::ITrackNavigationController> trackNavigationController{ this };
    muse::ContextInject<IMidiTrackNotes> midiTrackNotes{ this };
    muse::ContextInject<muse::IInteractive> interactive{ this };

public:
    MidiTrackController(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    void init();

private:
    muse::Ret newMidiTrack();
    muse::Ret toggleLock(const muse::rcommand::Params& params, bool key);
    muse::Ret quantize(const muse::rcommand::Params& params);
    muse::Ret transposeTrack(const muse::rcommand::Params& params);
    muse::Ret transposeProject(int semitones);
    muse::Ret openSampler(const muse::rcommand::Params& params);
};
}
