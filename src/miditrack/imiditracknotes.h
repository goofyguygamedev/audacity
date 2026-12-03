/*
* Audacity: A Digital Audio Editor
*
* daw/main: reads and edits the notes, loop boxes and sound of MIDI tracks (au3 NoteTrack) for one project.
* Every edit is one undo step. Notes are identified by their index in notes(), which is sorted by start time.
*/
#pragma once

#include "framework/global/async/channel.h"
#include "framework/global/io/path.h"
#include "framework/global/modularity/imoduleinterface.h"
#include "framework/global/types/ret.h"

#include "trackedit/trackedittypes.h"

#include "miditracktypes.h"

namespace au::miditrack {
class IMidiTrackNotes : MODULE_EXPORT_INTERFACE
{
    INTERFACE_ID(IMidiTrackNotes)
public:
    virtual ~IMidiTrackNotes() = default;

    //! All notes of a MIDI track, in project time, sorted by start; empty for other tracks
    virtual MidiNotes notes(trackedit::TrackId trackId) const = 0;
    virtual MidiRegions regions(trackedit::TrackId trackId) const = 0;
    //! Notes or loop boxes changed (INVALID_TRACK: maybe all tracks, e.g. after undo)
    virtual muse::async::Channel<trackedit::TrackId> notesChanged() const = 0;

    //! The project's tempo and time signature
    virtual BeatGrid beatGrid() const = 0;

    //! Replace the track's notes with a Standard MIDI File, on the project's beat grid from bar 1
    virtual muse::Ret loadMidiFile(trackedit::TrackId trackId, const muse::io::path_t& path) = 0;
    //! Add a MIDI file as a loop box at the bar nearest to `atTime`, at the project tempo, transposed. For preset patterns.
    virtual muse::Ret insertMidiFile(trackedit::TrackId trackId, const muse::io::path_t& path, double atTime, int transposeSemitones) = 0;
    //! Add recorded notes; their loop box spans whole bars around the take
    virtual void addRecordedNotes(trackedit::TrackId trackId, const MidiNotes& notes, double takeStart, double takeEnd) = 0;

    //! Move a loop box's end (its drag handle): repeats the loop up to there, the last time maybe partially
    virtual void setRegionEnd(trackedit::TrackId trackId, size_t regionIndex, double end) = 0;
    //! Move a loop box and its notes (dragged by its top edge)
    virtual void moveRegion(trackedit::TrackId trackId, size_t regionIndex, double newStart) = 0;
    //! Delete a loop box and its notes
    virtual void deleteRegion(trackedit::TrackId trackId, size_t regionIndex) = 0;
    //! A loop box's fades: lengths in seconds and curve points (pushes an undo step when `completed`)
    virtual void setRegionFades(trackedit::TrackId trackId, size_t regionIndex, const MidiRegion& fades, bool completed) = 0;

    // Piano-roll editing
    virtual void addNote(trackedit::TrackId trackId, const MidiNote& note) = 0;
    //! Replace notes (by index in notes()) with new versions, as one undo step
    virtual void updateNotes(trackedit::TrackId trackId, const std::vector<size_t>& noteIndices, const MidiNotes& notes) = 0;
    virtual void deleteNotes(trackedit::TrackId trackId, const std::vector<size_t>& noteIndices) = 0;

    virtual MidiTrackSoundInfo trackSound(trackedit::TrackId trackId) const = 0;
    virtual void setTrackSound(trackedit::TrackId trackId, const MidiTrackSoundInfo& sound) = 0;
    virtual muse::async::Channel<trackedit::TrackId> trackSoundChanged() const = 0;

    //! Track volume (dB) and pan (-1..1); heard live; pushes an undo step when `completed`
    virtual double trackVolumeDb(trackedit::TrackId trackId) const = 0;
    virtual double trackPan(trackedit::TrackId trackId) const = 0;
    virtual void setTrackMix(trackedit::TrackId trackId, double volumeDb, double pan, bool completed) = 0;

    //! Which pitches the track shows (header keyboard and lane); not saved, not undoable
    //! Locks against following the project key/tempo (any track kind; undoable)
    virtual TrackLocks trackLocks(trackedit::TrackId trackId) const = 0;
    virtual void setTrackLocks(trackedit::TrackId trackId, const TrackLocks& locks) = 0;
    virtual muse::async::Channel<trackedit::TrackId> trackLocksChanged() const = 0; //!< also for key/tempo below

    //! The track's own key and tempo (MIDI tracks). Setting one transposes / re-times the track's
    //! notes from its current key/tempo (its own, else the project's). Undoable.
    virtual TrackMusic trackMusic(trackedit::TrackId trackId) const = 0;
    virtual void setTrackKey(trackedit::TrackId trackId, int tonic, bool minor) = 0;
    virtual void setTrackTempo(trackedit::TrackId trackId, double tempo) = 0;
    //! Linked (default): the track follows the project tempo. Unlinked: it keeps its own tempo
    //! (starting at the project's) and doesn't follow project changes. Re-linking re-times it to the project tempo.
    virtual bool isTrackTempoLinked(trackedit::TrackId trackId) const = 0;
    virtual void setTrackTempoLinked(trackedit::TrackId trackId, bool linked) = 0;

    virtual PitchView pitchView(trackedit::TrackId trackId) const = 0;
    virtual void setPitchView(trackedit::TrackId trackId, const PitchView& view) = 0;
    virtual muse::async::Channel<trackedit::TrackId> pitchViewChanged() const = 0;
};
}
