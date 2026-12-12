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
#include "framework/global/types/retval.h"

#include "trackedit/trackedittypes.h"

#include "miditracktypes.h"
#include "newsong.h"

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
    //! `name` labels the new loop box (its right-click menu); empty = the file name
    virtual muse::Ret insertMidiFile(trackedit::TrackId trackId, const muse::io::path_t& path, double atTime, int transposeSemitones,
                                     const std::string& name = {}) = 0;
    //! daw/main: a MIDI file's notes as insertMidiFile() would add them (from 0, at the project tempo,
    //! transposed) and the loop length in whole bars; for previews. Changes nothing.
    virtual MidiNotes patternNotes(const muse::io::path_t& path, int transposeSemitones, double& loopSeconds, muse::Ret& ret) const = 0;
    //! daw/main: add a whole arrangement as new MIDI tracks (at the end of the track list), after setting
    //! the project's tempo/time signature and key if asked (tracks that follow them move along). Pushes
    //! no undo step: the caller pushes one for all of it. Returns the new tracks in order.
    virtual muse::RetVal<std::vector<trackedit::TrackId> > buildSong(const NewSong& song) = 0;
    //! Add recorded notes; their loop box spans whole bars around the take
    virtual void addRecordedNotes(trackedit::TrackId trackId, const MidiNotes& notes, double takeStart, double takeEnd) = 0;

    //! Move a loop box's end (its drag handle): repeats the loop up to there, the last time maybe partially
    virtual void setRegionEnd(trackedit::TrackId trackId, size_t regionIndex, double end) = 0;
    //! Move a loop box's left and right edges (dragging its sides); see trimRegion()
    virtual void trimRegion(trackedit::TrackId trackId, size_t regionIndex, double newStart, double newEnd) = 0;
    //! Move a loop box and its notes (dragged by its top edge)
    virtual void moveRegion(trackedit::TrackId trackId, size_t regionIndex, double newStart) = 0;
    //! Add a loop box with its notes (paste of a whole pattern), as one undo step
    virtual void addRegion(trackedit::TrackId trackId, const MidiRegion& region, const MidiNotes& notes) = 0;
    //! Delete a loop box and its notes
    virtual void deleteRegion(trackedit::TrackId trackId, size_t regionIndex) = 0;
    //! A loop box's fades: lengths in seconds and curve points (pushes an undo step when `completed`)
    virtual void setRegionFades(trackedit::TrackId trackId, size_t regionIndex, const MidiRegion& fades, bool completed) = 0;

    // Piano-roll editing
    virtual void addNote(trackedit::TrackId trackId, const MidiNote& note) = 0;
    //! Add several notes as one undo step (paste)
    virtual void addNotes(trackedit::TrackId trackId, const MidiNotes& notes) = 0;
    //! Replace notes (by index in notes()) with new versions, as one undo step
    virtual void updateNotes(trackedit::TrackId trackId, const std::vector<size_t>& noteIndices, const MidiNotes& notes) = 0;
    virtual void deleteNotes(trackedit::TrackId trackId, const std::vector<size_t>& noteIndices) = 0;
    //! daw/main: quantize a loop box's notes (regionIndex), or the whole track's (-1), as one undo step
    virtual void quantize(trackedit::TrackId trackId, int regionIndex, const QuantizeSettings& settings) = 0;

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
    //! Move a track's notes by semitones (drum tracks: nothing). A move that isn't whole octaves also moves
    //! the track's key (its own, else the project's becomes its own). False (nothing changed) when a note
    //! would leave the MIDI range. One undo step.
    virtual bool transposeTrack(trackedit::TrackId trackId, int semitones) = 0;
    //! Transpose the project: whole octaves move every MIDI track that follows the project key (not drums,
    //! not key-locked); other moves change the project key, and everything that follows it moves along.
    //! False when nothing could move. One undo step.
    virtual bool transposeProject(int semitones) = 0;
    //! Linked (default): the track follows the project tempo. Unlinked: it keeps its own tempo
    //! (starting at the project's) and doesn't follow project changes. Re-linking re-times it to the project tempo.
    virtual bool isTrackTempoLinked(trackedit::TrackId trackId) const = 0;
    virtual void setTrackTempoLinked(trackedit::TrackId trackId, bool linked) = 0;

    virtual PitchView pitchView(trackedit::TrackId trackId) const = 0;
    virtual void setPitchView(trackedit::TrackId trackId, const PitchView& view) = 0;
    virtual muse::async::Channel<trackedit::TrackId> pitchViewChanged() const = 0;
};
}
