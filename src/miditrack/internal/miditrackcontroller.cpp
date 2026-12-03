/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "miditrackcontroller.h"

#include "framework/global/translation.h"

#include "au3-note-track/NoteTrack.h"
#include "au3-project/Project.h"

#include "au3wrap/internal/domconverter.h"
#include "au3wrap/internal/wxtypes_convert.h"

#include "../miditrackcommands.h"

using namespace au::miditrack;
using namespace muse;

void MidiTrackController::init()
{
    commandDispatcher()->onRequest(this, MIDITRACK_NEW_MIDI_TRACK_COMMAND, [this]() { return newMidiTrack(); });
    commandDispatcher()->onRequest(this, MIDITRACK_TOGGLE_KEY_LOCK_COMMAND, [this](const muse::rcommand::Params& params) {
        return toggleLock(params, true);
    });

}

Ret MidiTrackController::newMidiTrack()
{
    const auto project = globalContext()->currentProject();
    const auto trackeditProject = globalContext()->currentTrackeditProject();
    if (!project || !trackeditProject) {
        return make_ret(Ret::Code::InternalError);
    }

    auto* au3Project = reinterpret_cast<AudacityProject*>(project->au3ProjectPtr());
    NoteTrack* track = NoteTrack::New(*au3Project);
    if (!track) {
        return make_ret(Ret::Code::InternalError);
    }
    //: Default name of a new MIDI track
    track->SetName(au3::wxFromString(muse::mtrc("miditrack", "MIDI")));

    trackeditProject->notifyAboutTrackAdded(au3::DomConverter::track(track));

    const trackedit::TrackId trackId = track->GetId();
    selectionController()->setSelectedTracks({ trackId });
    trackNavigationController()->setFocus(trackedit::TrackFocus::track(trackId));

    projectHistory()->pushHistoryState(muse::trc("miditrack", "Created new MIDI track"),
                                       //: Undo history entry name; shown after Undo and Redo in the Edit menu
                                       muse::trc("miditrack", "New track"));
    return make_ok();
}

Ret MidiTrackController::toggleLock(const muse::rcommand::Params& params, bool key)
{
    if (!params.contains(MIDITRACK_TRACK_ID_PARAM) || !midiTrackNotes()) {
        return make_ret(Ret::Code::BadArgs);
    }
    const trackedit::TrackId trackId = params.at(MIDITRACK_TRACK_ID_PARAM).toInt();
    TrackLocks locks = midiTrackNotes()->trackLocks(trackId);
    if (key) {
        locks.key = !locks.key;
    } else {
        locks.tempo = !locks.tempo;
    }
    midiTrackNotes()->setTrackLocks(trackId, locks);
    return make_ok();
}
