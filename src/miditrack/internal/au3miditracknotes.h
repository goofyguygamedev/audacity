/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#pragma once

#include <map>
#include <memory>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "context/iglobalcontext.h"
#include "trackedit/iprojecthistory.h"
#include "trackedit/itrackeditinteraction.h"

#include "au3wrap/au3types.h"

#include "../imiditracknotes.h"

class NoteTrack;
class Alg_seq;

namespace au::miditrack {
class Au3MidiTrackNotes : public IMidiTrackNotes, public muse::async::Asyncable, public muse::Contextable
{
    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<trackedit::IProjectHistory> projectHistory{ this };
    muse::ContextInject<trackedit::ITrackeditInteraction> trackeditInteraction{ this };

public:
    Au3MidiTrackNotes(const muse::modularity::ContextPtr& ctx)
        : muse::Contextable(ctx) {}

    void init();

    MidiNotes notes(trackedit::TrackId trackId) const override;
    MidiRegions regions(trackedit::TrackId trackId) const override;
    muse::async::Channel<trackedit::TrackId> notesChanged() const override;
    BeatGrid beatGrid() const override;

    muse::Ret loadMidiFile(trackedit::TrackId trackId, const muse::io::path_t& path) override;
    MidiNotes patternNotes(const muse::io::path_t& path, int transposeSemitones, double& loopSeconds, muse::Ret& ret) const override;
    muse::Ret insertMidiFile(trackedit::TrackId trackId, const muse::io::path_t& path, double atTime, int transposeSemitones,
                             const std::string& name = {}) override;
    void addRecordedNotes(trackedit::TrackId trackId, const MidiNotes& notes, double takeStart, double takeEnd) override;
    muse::RetVal<std::vector<trackedit::TrackId> > buildSong(const NewSong& song) override;

    void setRegionEnd(trackedit::TrackId trackId, size_t regionIndex, double end) override;
    void addRegion(trackedit::TrackId trackId, const MidiRegion& region, const MidiNotes& notes) override;
    void trimRegion(trackedit::TrackId trackId, size_t regionIndex, double newStart, double newEnd) override;
    void moveRegion(trackedit::TrackId trackId, size_t regionIndex, double newStart) override;
    void deleteRegion(trackedit::TrackId trackId, size_t regionIndex) override;
    void setRegionFades(trackedit::TrackId trackId, size_t regionIndex, const MidiRegion& fades, bool completed) override;

    void addNote(trackedit::TrackId trackId, const MidiNote& note) override;
    void addNotes(trackedit::TrackId trackId, const MidiNotes& notes) override;
    void updateNotes(trackedit::TrackId trackId, const std::vector<size_t>& noteIndices, const MidiNotes& notes) override;
    void deleteNotes(trackedit::TrackId trackId, const std::vector<size_t>& noteIndices) override;
    void quantize(trackedit::TrackId trackId, int regionIndex, const QuantizeSettings& settings) override;

    MidiTrackSoundInfo trackSound(trackedit::TrackId trackId) const override;
    void setTrackSound(trackedit::TrackId trackId, const MidiTrackSoundInfo& sound) override;
    muse::async::Channel<trackedit::TrackId> trackSoundChanged() const override;

    double trackVolumeDb(trackedit::TrackId trackId) const override;
    double trackPan(trackedit::TrackId trackId) const override;
    void setTrackMix(trackedit::TrackId trackId, double volumeDb, double pan, bool completed) override;

    TrackLocks trackLocks(trackedit::TrackId trackId) const override;
    void setTrackLocks(trackedit::TrackId trackId, const TrackLocks& locks) override;
    muse::async::Channel<trackedit::TrackId> trackLocksChanged() const override;

    TrackMusic trackMusic(trackedit::TrackId trackId) const override;
    void setTrackKey(trackedit::TrackId trackId, int tonic, bool minor) override;
    bool transposeTrack(trackedit::TrackId trackId, int semitones) override;
    bool transposeProject(int semitones) override;
    void setTrackTempo(trackedit::TrackId trackId, double tempo) override;
    bool isTrackTempoLinked(trackedit::TrackId trackId) const override;
    void setTrackTempoLinked(trackedit::TrackId trackId, bool linked) override;

    PitchView pitchView(trackedit::TrackId trackId) const override;
    void setPitchView(trackedit::TrackId trackId, const PitchView& view) override;
    muse::async::Channel<trackedit::TrackId> pitchViewChanged() const override;

private:
    NoteTrack* findNoteTrack(trackedit::TrackId trackId) const;
    static std::unique_ptr<Alg_seq> readMidiFile(const muse::io::path_t& path, muse::Ret& ret);
    //! A MIDI file's notes in seconds at the project tempo (beats kept), starting at 0, plus its length
    MidiNotes midiFileNotes(const muse::io::path_t& path, int transpose, double& lengthSeconds, muse::Ret& ret) const;

    static MidiNotes readNotes(const NoteTrack& track);
    static void writeNotes(NoteTrack& track, const MidiNotes& notes);
    static MidiRegions readRegions(const NoteTrack& track);
    static void writeRegions(NoteTrack& track, const MidiRegions& regions);

    void commit(trackedit::TrackId trackId, const std::string& longName, const std::string& shortName);
    //! Playing MIDI sequences take the track's current notes (all MIDI tracks for INVALID_TRACK), then
    //! notesChanged is sent. Every note change goes through here, so edits are heard while playing.
    void notifyNotesChanged(trackedit::TrackId trackId);
    au3::Au3Track* findTrack(trackedit::TrackId trackId) const;

    //! Tracks follow the project key and tempo (unless locked). Called from inside the key/tempo
    //! setter, before its undo state is pushed, so the changes join that undo step.
    void subscribeToProjectEdits();
    void followKeyChange(const trackedit::MusicalKey& oldKey, const trackedit::MusicalKey& newKey);
    //! Move every track that follows the project key (MIDI, and audio clips' pitch when `audio`); no undo push
    bool shiftFollowingTracks(int semitones, bool audio);
    void followTempoChange(double oldTempo, double newTempo, bool stretch);

    muse::async::Channel<trackedit::TrackId> m_notesChanged;
    muse::async::Channel<trackedit::TrackId> m_trackSoundChanged;
    muse::async::Channel<trackedit::TrackId> m_pitchViewChanged;
    muse::async::Channel<trackedit::TrackId> m_trackLocksChanged;
    std::map<trackedit::TrackId, PitchView> m_pitchViews; //!< only manual (scrolled/zoomed) views
};
}
