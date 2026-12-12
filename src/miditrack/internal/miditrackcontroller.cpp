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
#include "../midilibrarytypes.h"

using namespace au::miditrack;
using namespace muse;

void MidiTrackController::init()
{
    commandDispatcher()->onRequest(this, MIDITRACK_NEW_MIDI_TRACK_COMMAND, [this]() { return newMidiTrack(); });
    commandDispatcher()->onRequest(this, MIDITRACK_TOGGLE_KEY_LOCK_COMMAND, [this](const muse::rcommand::Params& params) {
        return toggleLock(params, true);
    });
    commandDispatcher()->onRequest(this, MIDITRACK_SAMPLE_TO_INSTRUMENT_COMMAND, [this](const muse::rcommand::Params& params) {
        return openSampler(params);
    });
    commandDispatcher()->onRequest(this, MIDITRACK_QUANTIZE_COMMAND, [this](const muse::rcommand::Params& params) {
        return quantize(params);
    });
    commandDispatcher()->onRequest(this, MIDITRACK_TRANSPOSE_COMMAND, [this](const muse::rcommand::Params& params) {
        return transposeTrack(params);
    });
    commandDispatcher()->onRequest(this, MIDITRACK_PROJECT_OCTAVE_UP_COMMAND, [this]() { return transposeProject(12); });
    commandDispatcher()->onRequest(this, MIDITRACK_PROJECT_OCTAVE_DOWN_COMMAND, [this]() { return transposeProject(-12); });
    commandDispatcher()->onRequest(this, MIDITRACK_PROJECT_SEMITONE_UP_COMMAND, [this]() { return transposeProject(1); });
    commandDispatcher()->onRequest(this, MIDITRACK_PROJECT_SEMITONE_DOWN_COMMAND, [this]() { return transposeProject(-1); });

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

Ret MidiTrackController::openSampler(const muse::rcommand::Params& params)
{
    if (!params.contains(MIDITRACK_TRACK_ID_PARAM) || !interactive()) {
        return make_ret(Ret::Code::BadArgs);
    }
    const muse::Uri uri(MIDITRACK_SAMPLE_TO_INSTRUMENT_URI);
    if (interactive()->isOpened(uri).val) {
        return make_ok();
    }
    muse::UriQuery query(uri);
    query.addParam("trackId", muse::Val(static_cast<int>(params.at(MIDITRACK_TRACK_ID_PARAM).toInt())));
    // From a clip's menu: sample that clip
    if (params.contains(MIDITRACK_START_PARAM) && params.contains(MIDITRACK_END_PARAM)) {
        query.addParam("clipStart", muse::Val(params.at(MIDITRACK_START_PARAM).toDouble()));
        query.addParam("clipEnd", muse::Val(params.at(MIDITRACK_END_PARAM).toDouble()));
    }
    interactive()->open(query);
    return make_ok();
}

Ret MidiTrackController::quantize(const muse::rcommand::Params& params)
{
    if (!params.contains(MIDITRACK_TRACK_ID_PARAM) || !params.contains(MIDITRACK_QUANTIZE_GRID_PARAM) || !midiTrackNotes()) {
        return make_ret(Ret::Code::BadArgs);
    }
    const trackedit::TrackId trackId = params.at(MIDITRACK_TRACK_ID_PARAM).toInt();
    const int grid = params.at(MIDITRACK_QUANTIZE_GRID_PARAM).toInt();
    const bool triplet = params.contains(MIDITRACK_QUANTIZE_TRIPLET_PARAM) && params.at(MIDITRACK_QUANTIZE_TRIPLET_PARAM).toBool();
    const bool lengths = params.contains(MIDITRACK_QUANTIZE_LENGTHS_PARAM) && params.at(MIDITRACK_QUANTIZE_LENGTHS_PARAM).toBool();
    if (grid <= 0) {
        return make_ret(Ret::Code::BadArgs);
    }
    midiTrackNotes()->quantize(trackId, -1, quantizeSettings(grid, triplet, lengths));
    return make_ok();
}

Ret MidiTrackController::transposeTrack(const muse::rcommand::Params& params)
{
    if (!params.contains(MIDITRACK_TRACK_ID_PARAM) || !params.contains(MIDITRACK_SEMITONES_PARAM) || !midiTrackNotes()) {
        return make_ret(Ret::Code::BadArgs);
    }
    const trackedit::TrackId trackId = params.at(MIDITRACK_TRACK_ID_PARAM).toInt();
    const int semitones = params.at(MIDITRACK_SEMITONES_PARAM).toInt();
    if (!midiTrackNotes()->transposeTrack(trackId, semitones) && interactive() && !midiTrackNotes()->notes(trackId).empty()
        && midiTrackNotes()->trackSound(trackId).bank != DRUM_KIT_BANK) {
        interactive()->info(muse::trc("miditrack", "Can't transpose the track"), muse::IInteractive::Text(
                            muse::trc("miditrack", "Some notes would go above or below the highest or lowest MIDI note.")));
    }
    return make_ok();
}

Ret MidiTrackController::transposeProject(int semitones)
{
    if (!midiTrackNotes()) {
        return make_ret(Ret::Code::InternalError);
    }
    midiTrackNotes()->transposeProject(semitones);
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
