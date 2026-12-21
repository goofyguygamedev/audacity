/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "au3miditracknotes.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

#include "framework/global/io/path.h"
#include "framework/global/log.h"
#include "framework/global/translation.h"

#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/NoteTrackSynth.h"
#include "au3-note-track/MidiLoopRegions.h"
#include "au3-note-track/MidiTrackSound.h"
#include "au3-note-track/TrackMusicLocks.h"
#include "au3-wave-track/WaveTrack.h"
#include "au3-project/Project.h"
#include "allegro.h"

#include "au3-numeric-formats/ProjectMusicalKey.h"
#include "au3-numeric-formats/ProjectTimeSignature.h"

#include "au3wrap/internal/domaccessor.h"
#include "au3wrap/internal/domconverter.h"
#include "au3wrap/internal/wxtypes_convert.h"

using namespace au::miditrack;
using namespace au::au3;

namespace {
bool noteLess(const MidiNote& a, const MidiNote& b)
{
    return a.startTime != b.startTime ? a.startTime < b.startTime : a.pitch < b.pitch;
}

MidiNote clampNote(MidiNote n)
{
    n.startTime = std::max(0.0, n.startTime);
    n.duration = std::max(0.01, n.duration);
    n.pitch = std::clamp(n.pitch, 0, 127);
    n.velocity = std::clamp(n.velocity, 1, 127);
    return n;
}
}

void Au3MidiTrackNotes::init()
{
    if (globalContext()) {
        globalContext()->currentTrackeditProjectChanged().onNotify(this, [this]() { subscribeToProjectEdits(); });
        subscribeToProjectEdits();
    }

    // Undo, redo and other edits can change notes and sounds: refresh every MIDI track view
    if (projectHistory()) {
        projectHistory()->historyChanged().onReceive(this, [this](const auto&) {
            notifyNotesChanged(trackedit::INVALID_TRACK);
            m_trackSoundChanged.send(trackedit::INVALID_TRACK);
        });
    }
}

au::au3::Au3Track* Au3MidiTrackNotes::findTrack(trackedit::TrackId trackId) const
{
    const auto project = globalContext()->currentProject();
    if (!project) {
        return nullptr;
    }
    auto* au3Project = reinterpret_cast<AudacityProject*>(project->au3ProjectPtr());
    return DomAccessor::findTrack(*au3Project, Au3TrackId(trackId));
}

NoteTrack* Au3MidiTrackNotes::findNoteTrack(trackedit::TrackId trackId) const
{
    const auto project = globalContext()->currentProject();
    if (!project) {
        return nullptr;
    }
    auto* au3Project = reinterpret_cast<AudacityProject*>(project->au3ProjectPtr());
    return dynamic_cast<NoteTrack*>(DomAccessor::findTrack(*au3Project, Au3TrackId(trackId)));
}

// ---- reading and writing the NoteTrack

MidiNotes Au3MidiTrackNotes::readNotes(const NoteTrack& track)
{
    MidiNotes result;
    const double origin = track.GetStartTime();
    Alg_seq& seq = track.GetSeq();
    seq.convert_to_seconds();

    Alg_iterator iter(&seq, false);
    iter.begin();
    while (Alg_event_ptr event = iter.next()) {
        if (!event->is_note()) {
            continue;
        }
        auto* note = static_cast<Alg_note_ptr>(event);
        MidiNote n;
        n.startTime = origin + note->time;
        n.duration = note->dur;
        n.pitch = std::clamp(static_cast<int>(note->pitch + 0.5), 0, 127);
        n.velocity = std::clamp(static_cast<int>(note->loud + 0.5), 1, 127);
        result.push_back(n);
    }
    iter.end();
    std::stable_sort(result.begin(), result.end(), noteLess);
    return result;
}

void Au3MidiTrackNotes::writeNotes(NoteTrack& track, const MidiNotes& notes)
{
    // Rebuild the sequence from the notes, in project seconds from time 0. Only notes are kept:
    // MIDI tracks play one instrument, so a file's controllers and program changes aren't used.
    auto seq = std::make_unique<Alg_seq>();
    seq->convert_to_seconds();
    double end = 0.0;
    long id = 0;
    for (const MidiNote& raw : notes) {
        const MidiNote n = clampNote(raw);
        seq->add_event(seq->create_note(n.startTime, 0, id++, static_cast<float>(n.pitch), static_cast<float>(n.velocity), n.duration), 0);
        end = std::max(end, n.startTime + n.duration);
    }
    seq->set_dur(end);
    track.SetSequence(std::move(seq));
    track.MoveTo(0.0);
}

MidiRegions Au3MidiTrackNotes::readRegions(const NoteTrack& track)
{
    MidiRegions result;
    for (const auto& r : MidiLoopRegions::Get(track).regions) {
        MidiRegion region { r.start, r.end, r.loopLength, r.fadeIn, r.fadeOut, r.fadeInCurve, r.fadeOutCurve, r.name, {} };
        for (const auto& c : r.effectCurves) {
            region.effectCurves.push_back({ c.id, c.points });
        }
        result.push_back(std::move(region));
    }
    return result;
}

void Au3MidiTrackNotes::writeRegions(NoteTrack& track, const MidiRegions& regions)
{
    auto& stored = MidiLoopRegions::Get(track).regions;
    stored.clear();
    for (const MidiRegion& r : regions) {
        MidiLoopRegions::Region region { r.start, r.end, r.loopLength, r.fadeIn, r.fadeOut, r.fadeInCurve, r.fadeOutCurve, r.name, {} };
        for (const auto& c : r.effectCurves) {
            region.effectCurves.push_back({ c.id, c.points });
        }
        stored.push_back(std::move(region));
    }
}

void Au3MidiTrackNotes::commit(trackedit::TrackId trackId, const std::string& longName, const std::string& shortName)
{
    projectHistory()->pushHistoryState(longName, shortName);
    notifyNotesChanged(trackId);
}

MidiNotes Au3MidiTrackNotes::notes(trackedit::TrackId trackId) const
{
    const NoteTrack* track = findNoteTrack(trackId);
    return track ? readNotes(*track) : MidiNotes {};
}

MidiRegions Au3MidiTrackNotes::regions(trackedit::TrackId trackId) const
{
    const NoteTrack* track = findNoteTrack(trackId);
    return track ? readRegions(*track) : MidiRegions {};
}

void Au3MidiTrackNotes::notifyNotesChanged(trackedit::TrackId trackId)
{
    // daw/main: edits while playing (and undo/redo) are heard at the next audio block
    if (NoteTrackSynthSequence::HasLiveSequences()) {
        if (trackId == trackedit::INVALID_TRACK) {
            const auto project = globalContext() ? globalContext()->currentProject() : nullptr;
            if (project) {
                auto* au3Project = reinterpret_cast<AudacityProject*>(project->au3ProjectPtr());
                for (const NoteTrack* track : ::TrackList::Get(*au3Project).Any<const NoteTrack>()) {
                    NoteTrackSynthSequence::UpdateLiveNotes(*track);
                }
            }
        } else if (const NoteTrack* track = findNoteTrack(trackId)) {
            NoteTrackSynthSequence::UpdateLiveNotes(*track);
        }
    }
    m_notesChanged.send(trackId);
}

muse::async::Channel<au::trackedit::TrackId> Au3MidiTrackNotes::notesChanged() const
{
    return m_notesChanged;
}

BeatGrid Au3MidiTrackNotes::beatGrid() const
{
    BeatGrid grid;
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (project) {
        const trackedit::TimeSignature ts = project->timeSignature();
        if (ts.tempo > 0.0) {
            grid.tempo = ts.tempo;
        }
        if (ts.upper > 0) {
            grid.beatsPerBar = ts.upper;
        }
        if (ts.lower > 0) {
            grid.beatUnit = ts.lower;
        }
    }
    return grid;
}

// ---- MIDI files

std::unique_ptr<Alg_seq> Au3MidiTrackNotes::readMidiFile(const muse::io::path_t& path, muse::Ret& ret)
{
    // Open through std::filesystem so non-ASCII Windows paths work
    std::ifstream file(std::filesystem::u8path(path.toStdString()), std::ios::binary);
    if (!file) {
        ret = muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The MIDI file could not be opened."));
        return {};
    }
    double offset = 0.0;
    auto seq = std::make_unique<Alg_seq>(file, true, &offset);
    if (seq->get_read_error() != alg_no_error) {
        ret = muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "This is not a valid MIDI file."));
        return {};
    }
    ret = muse::make_ok();
    return seq;
}

MidiNotes Au3MidiTrackNotes::midiFileNotes(const muse::io::path_t& path, int transpose, double& lengthSeconds, muse::Ret& ret) const
{
    MidiNotes result;
    auto seq = readMidiFile(path, ret);
    if (!seq) {
        return result;
    }
    // On the beat: keep the file's beats and play them at the project tempo
    const BeatGrid grid = beatGrid();
    const double secondsPerQuarter = 60.0 / grid.tempo;
    seq->convert_to_beats();
    lengthSeconds = seq->get_beat_dur() * secondsPerQuarter;

    Alg_iterator iter(seq.get(), false);
    iter.begin();
    while (Alg_event_ptr event = iter.next()) {
        if (!event->is_note()) {
            continue;
        }
        auto* note = static_cast<Alg_note_ptr>(event);
        MidiNote n;
        n.startTime = note->time * secondsPerQuarter;
        n.duration = note->dur * secondsPerQuarter;
        n.pitch = std::clamp(static_cast<int>(note->pitch + 0.5) + transpose, 0, 127);
        n.velocity = std::clamp(static_cast<int>(note->loud + 0.5), 1, 127);
        result.push_back(n);
        lengthSeconds = std::max(lengthSeconds, n.startTime + n.duration);
    }
    iter.end();
    return result;
}

muse::Ret Au3MidiTrackNotes::loadMidiFile(trackedit::TrackId trackId, const muse::io::path_t& path)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return muse::make_ret(muse::Ret::Code::InternalError);
    }
    muse::Ret ret;
    double length = 0.0;
    MidiNotes notes = midiFileNotes(path, 0, length, ret);
    if (!ret) {
        return ret;
    }
    const double loop = wholeBars(length, beatGrid());
    writeNotes(*track, notes);
    MidiRegion region { 0.0, loop, loop };
    region.name = muse::io::completeBasename(path).toStdString();
    writeRegions(*track, { region });

    commit(trackId, muse::trc("miditrack", "Loaded MIDI file"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Load MIDI"));
    return muse::make_ok();
}

MidiNotes Au3MidiTrackNotes::patternNotes(const muse::io::path_t& path, int transpose, double& loopSeconds, muse::Ret& ret) const
{
    double length = 0.0;
    MidiNotes notes = midiFileNotes(path, transpose, length, ret);
    loopSeconds = ret ? wholeBars(length, beatGrid()) : 0.0;
    return notes;
}

muse::Ret Au3MidiTrackNotes::insertMidiFile(trackedit::TrackId trackId, const muse::io::path_t& path, double atTime, int transpose,
                                            const std::string& name)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return muse::make_ret(muse::Ret::Code::InternalError);
    }
    muse::Ret ret;
    double length = 0.0;
    MidiNotes pattern = midiFileNotes(path, transpose, length, ret);
    if (!ret) {
        return ret;
    }

    const BeatGrid grid = beatGrid();
    const double start = std::max(0.0, snapToGrid(atTime, grid.barSeconds()));
    const double loop = wholeBars(length, grid);

    MidiNotes notes = readNotes(*track);
    for (MidiNote n : pattern) {
        n.startTime += start;
        notes.push_back(n);
    }
    std::stable_sort(notes.begin(), notes.end(), noteLess);
    MidiRegions regions = readRegions(*track);
    MidiRegion region { start, start + loop, loop };
    region.name = name.empty() ? muse::io::completeBasename(path).toStdString() : name;
    regions.push_back(region);
    std::sort(regions.begin(), regions.end(), [](const MidiRegion& a, const MidiRegion& b) { return a.start < b.start; });

    writeNotes(*track, notes);
    writeRegions(*track, regions);
    commit(trackId, muse::trc("miditrack", "Added MIDI pattern"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Add pattern"));
    return muse::make_ok();
}

void Au3MidiTrackNotes::addRecordedNotes(trackedit::TrackId trackId, const MidiNotes& recorded, double takeStart, double takeEnd)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track || recorded.empty()) {
        return;
    }
    const BeatGrid grid = beatGrid();
    const double bar = grid.barSeconds();
    const double start = std::max(0.0, snapDown(takeStart, bar));
    const double end = std::max(start + bar, start + wholeBars(std::max(takeEnd, start) - start, grid));

    MidiNotes notes = readNotes(*track);
    notes.insert(notes.end(), recorded.begin(), recorded.end());
    std::stable_sort(notes.begin(), notes.end(), noteLess);
    MidiRegions regions = readRegions(*track);
    MidiRegion region { start, end, end - start };
    //: Name of a MIDI loop box made by recording (shown in its right-click menu)
    region.name = muse::trc("miditrack", "Recording");
    regions.push_back(region);
    std::sort(regions.begin(), regions.end(), [](const MidiRegion& a, const MidiRegion& b) { return a.start < b.start; });

    writeNotes(*track, notes);
    writeRegions(*track, regions);
    commit(trackId, muse::trc("miditrack", "Recorded MIDI"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Record MIDI"));
}

// ---- daw/main: a whole song at once (random song generator)

muse::RetVal<std::vector<au::trackedit::TrackId> > Au3MidiTrackNotes::buildSong(const NewSong& song)
{
    using Result = muse::RetVal<std::vector<trackedit::TrackId> >;
    const auto project = globalContext()->currentProject();
    const auto trackeditProject = globalContext()->currentTrackeditProject();
    if (!project || !trackeditProject) {
        return Result::make_ret(muse::make_ret(muse::Ret::Code::InternalError));
    }
    auto* au3Project = reinterpret_cast<AudacityProject*>(project->au3ProjectPtr());

    // Tempo and key straight on the project (their setters would push undo steps of their own); the
    // project's signals still tell the UI, and tracks that follow them move as with the setters
    if (song.setTempo && song.tempo > 0.0) {
        ProjectTimeSignature& signature = ProjectTimeSignature::Get(*au3Project);
        const double oldTempo = signature.GetTempo();
        signature.SetTempo(song.tempo);
        signature.SetUpperTimeSignature(std::max(1, song.beatsPerBar));
        signature.SetLowerTimeSignature(std::max(1, song.beatUnit));
        if (std::abs(oldTempo - song.tempo) > 1e-9 && oldTempo > 0.0) {
            followTempoChange(oldTempo, song.tempo, true);
        }
    }
    if (song.setKey) {
        const trackedit::MusicalKey oldKey = trackeditProject->musicalKey();
        const trackedit::MusicalKey newKey { std::clamp(song.keyTonic, 0, 11), song.keyMinor };
        if (!(oldKey == newKey)) {
            ProjectMusicalKey::Get(*au3Project).SetKey(newKey.tonic, newKey.minor);
            followKeyChange(oldKey, newKey);
        }
    }

    const BeatGrid grid = beatGrid();
    const double bar = grid.barSeconds();

    // Each pattern file is read once
    std::map<std::string, MidiNotes> files;
    const auto patternFile = [&](const std::string& path, muse::Ret& ret) -> const MidiNotes* {
        auto it = files.find(path);
        if (it == files.end()) {
            double length = 0.0;
            MidiNotes notes = midiFileNotes(muse::io::path_t(path), 0, length, ret);
            if (!ret) {
                return nullptr;
            }
            it = files.emplace(path, std::move(notes)).first;
        }
        ret = muse::make_ok();
        return &it->second;
    };

    uint64_t random = song.seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
    const auto nextRandom = [&random]() {
        // splitmix64: the same velocities for the same seed on every platform
        uint64_t z = (random += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    };
    const int jitter = static_cast<int>(std::lround(std::clamp(song.humanize, 0.0, 1.0) * 12.0));

    std::vector<trackedit::TrackId> created;
    for (const NewSongTrack& spec : song.tracks) {
        MidiNotes notes = spec.notes;
        MidiRegions regions = spec.regions;
        for (const NewSongClip& clip : spec.clips) {
            muse::Ret ret;
            const MidiNotes* pattern = patternFile(clip.path, ret);
            if (!pattern) {
                LOGW() << "Random song: skipped a pattern that could not be read: " << clip.path;
                continue;
            }
            MidiNotes transposed = *pattern;
            if (clip.transpose != 0 && canTranspose(transposed, clip.transpose)) {
                transposed = transposeNotes(transposed, clip.transpose);
            }
            const double start = song.startTime + clip.startBar * bar;
            for (MidiNote n : repeatClipNotes(transposed, clip, bar)) {
                n.startTime += start;
                if (jitter > 0) {
                    n.velocity = std::clamp(n.velocity + static_cast<int>(nextRandom() % (2 * jitter + 1)) - jitter, 1, 127);
                }
                notes.push_back(n);
            }
            MidiRegion region { start, start + std::max(1, clip.bars) * bar, std::min(clip.loopBars, std::max(1, clip.bars)) * bar };
            region.fadeIn = std::clamp(clip.fadeInBars * bar, 0.0, region.end - region.start);
            region.fadeOut = std::clamp(clip.fadeOutBars * bar, 0.0, region.end - region.start - region.fadeIn);
            region.name = clip.name;
            regions.push_back(std::move(region));
        }
        notes = untangleSamePitch(std::move(notes));
        std::sort(regions.begin(), regions.end(), [](const MidiRegion& a, const MidiRegion& b) { return a.start < b.start; });

        NoteTrack* track = NoteTrack::New(*au3Project);
        if (!track) {
            continue;
        }
        track->SetName(au3::wxFromString(muse::String::fromStdString(spec.name)));
        MidiTrackSound& sound = MidiTrackSound::Get(*track);
        sound.soundFont = spec.sound.soundFont;
        sound.bank = spec.sound.bank;
        sound.program = spec.sound.program;
        sound.chosen = spec.sound.chosen;
        sound.volume = static_cast<float>(dbToGain(spec.volumeDb));
        sound.pan = static_cast<float>(std::clamp(spec.pan, -1.0, 1.0));
        writeNotes(*track, notes);
        writeRegions(*track, regions);

        trackeditProject->notifyAboutTrackAdded(au3::DomConverter::track(track));
        created.push_back(track->GetId());
        notifyNotesChanged(track->GetId());
        m_trackSoundChanged.send(track->GetId());
    }
    return Result::make_ok(created);
}

// ---- loops and notes

void Au3MidiTrackNotes::setRegionEnd(trackedit::TrackId trackId, size_t regionIndex, double end)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    MidiRegions regions = readRegions(*track);
    if (regionIndex >= regions.size() || std::abs(regions[regionIndex].end - end) < 1e-6) {
        return;
    }
    const MidiNotes notes = au::miditrack::setRegionEnd(readNotes(*track), regions[regionIndex], end);
    writeNotes(*track, notes);
    writeRegions(*track, regions);
    commit(trackId, muse::trc("miditrack", "Extended MIDI loop"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Extend loop"));
}

void Au3MidiTrackNotes::addRegion(trackedit::TrackId trackId, const MidiRegion& region, const MidiNotes& added)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track || region.end <= region.start) {
        return;
    }
    MidiNotes notes = readNotes(*track);
    for (const MidiNote& n : added) {
        notes.push_back(clampNote(n));
    }
    std::stable_sort(notes.begin(), notes.end(), noteLess);
    MidiRegions regions = readRegions(*track);
    regions.push_back(region);
    std::sort(regions.begin(), regions.end(), [](const MidiRegion& a, const MidiRegion& b) { return a.start < b.start; });
    writeNotes(*track, notes);
    writeRegions(*track, regions);
    commit(trackId, muse::trc("miditrack", "Pasted MIDI pattern"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Paste pattern"));
}

void Au3MidiTrackNotes::trimRegion(trackedit::TrackId trackId, size_t regionIndex, double newStart, double newEnd)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    MidiRegions regions = readRegions(*track);
    if (regionIndex >= regions.size()
        || (std::abs(regions[regionIndex].start - newStart) < 1e-6 && std::abs(regions[regionIndex].end - newEnd) < 1e-6)) {
        return;
    }
    const MidiNotes notes = au::miditrack::trimRegion(readNotes(*track), regions[regionIndex], newStart, newEnd);
    std::sort(regions.begin(), regions.end(), [](const MidiRegion& a, const MidiRegion& b) { return a.start < b.start; });
    writeNotes(*track, notes);
    writeRegions(*track, regions);
    commit(trackId, muse::trc("miditrack", "Trimmed MIDI loop"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Trim loop"));
}

void Au3MidiTrackNotes::moveRegion(trackedit::TrackId trackId, size_t regionIndex, double newStart)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    MidiRegions regions = readRegions(*track);
    if (regionIndex >= regions.size() || std::abs(regions[regionIndex].start - newStart) < 1e-6) {
        return;
    }
    const MidiNotes notes = au::miditrack::moveRegion(readNotes(*track), regions[regionIndex], newStart);
    writeNotes(*track, notes);
    writeRegions(*track, regions);
    commit(trackId, muse::trc("miditrack", "Moved MIDI loop"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Move loop"));
}

void Au3MidiTrackNotes::deleteRegion(trackedit::TrackId trackId, size_t regionIndex)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    MidiRegions regions = readRegions(*track);
    if (regionIndex >= regions.size()) {
        return;
    }
    const MidiNotes notes = withoutRegionNotes(readNotes(*track), regions[regionIndex]);
    regions.erase(regions.begin() + static_cast<std::ptrdiff_t>(regionIndex));
    writeNotes(*track, notes);
    writeRegions(*track, regions);
    commit(trackId, muse::trc("miditrack", "Deleted MIDI loop"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Delete loop"));
}

void Au3MidiTrackNotes::setRegionFades(trackedit::TrackId trackId, size_t regionIndex, const MidiRegion& fades, bool completed)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    MidiRegions regions = readRegions(*track);
    if (regionIndex >= regions.size()) {
        return;
    }
    MidiRegion& r = regions[regionIndex];
    const double length = r.end - r.start;
    r.fadeIn = std::clamp(fades.fadeIn, 0.0, length);
    r.fadeOut = std::clamp(fades.fadeOut, 0.0, length - r.fadeIn);
    r.fadeInCurve = fades.fadeInCurve;
    r.fadeOutCurve = fades.fadeOutCurve;
    writeRegions(*track, regions);
    if (completed) {
        commit(trackId, muse::trc("miditrack", "Changed MIDI loop fade"),
               //: Undo history entry name; shown after Undo and Redo in the Edit menu
               muse::trc("miditrack", "Fade"));
    } else {
        notifyNotesChanged(trackId);
    }
}

void Au3MidiTrackNotes::addNote(trackedit::TrackId trackId, const MidiNote& note)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    MidiNotes notes = readNotes(*track);
    notes.push_back(clampNote(note));
    std::stable_sort(notes.begin(), notes.end(), noteLess);
    writeNotes(*track, notes);
    commit(trackId, muse::trc("miditrack", "Added note"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Add note"));
}

void Au3MidiTrackNotes::addNotes(trackedit::TrackId trackId, const MidiNotes& added)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track || added.empty()) {
        return;
    }
    MidiNotes notes = readNotes(*track);
    for (const MidiNote& n : added) {
        notes.push_back(clampNote(n));
    }
    std::stable_sort(notes.begin(), notes.end(), noteLess);
    writeNotes(*track, notes);
    commit(trackId, muse::trc("miditrack", "Pasted notes"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Paste notes"));
}

void Au3MidiTrackNotes::updateNotes(trackedit::TrackId trackId, const std::vector<size_t>& indices, const MidiNotes& updated)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track || indices.empty() || indices.size() != updated.size()) {
        return;
    }
    MidiNotes notes = readNotes(*track);
    for (size_t i = 0; i < indices.size(); ++i) {
        if (indices[i] < notes.size()) {
            notes[indices[i]] = clampNote(updated[i]);
        }
    }
    std::stable_sort(notes.begin(), notes.end(), noteLess);
    writeNotes(*track, notes);
    commit(trackId, muse::trc("miditrack", "Edited notes"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Edit notes"));
}

void Au3MidiTrackNotes::deleteNotes(trackedit::TrackId trackId, const std::vector<size_t>& indices)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track || indices.empty()) {
        return;
    }
    const MidiNotes notes = readNotes(*track);
    MidiNotes kept;
    for (size_t i = 0; i < notes.size(); ++i) {
        if (std::find(indices.begin(), indices.end(), i) == indices.end()) {
            kept.push_back(notes[i]);
        }
    }
    if (kept.size() == notes.size()) {
        return;
    }
    writeNotes(*track, kept);
    commit(trackId, muse::trc("miditrack", "Deleted notes"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Delete notes"));
}

void Au3MidiTrackNotes::quantize(trackedit::TrackId trackId, int regionIndex, const QuantizeSettings& settings)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    // The track's own tempo when it has one (unlinked), else the project's
    const double ownTempo = trackMusic(trackId).tempo;
    const double tempo = ownTempo > 0.0 ? ownTempo : beatGrid().tempo;
    const double wholeNote = 240.0 / std::max(1.0, tempo);

    const MidiNotes notes = readNotes(*track);
    const MidiNotes quantized = quantizeTrackNotes(notes, readRegions(*track), regionIndex, settings, wholeNote);
    const bool same = quantized.size() == notes.size()
                      && std::equal(quantized.begin(), quantized.end(), notes.begin(), [](const MidiNote& a, const MidiNote& b) {
        return std::abs(a.startTime - b.startTime) < 1e-9 && std::abs(a.duration - b.duration) < 1e-9 && a.pitch == b.pitch
               && a.velocity == b.velocity;
    });
    if (same) {
        return;
    }
    writeNotes(*track, quantized);
    commit(trackId, muse::trc("miditrack", "Quantized notes"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Quantize"));
}

// ---- sound

MidiTrackSoundInfo Au3MidiTrackNotes::trackSound(trackedit::TrackId trackId) const
{
    const NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return {};
    }
    const MidiTrackSound& sound = MidiTrackSound::Get(*track);
    return { sound.soundFont, sound.bank, sound.program, sound.chosen };
}

void Au3MidiTrackNotes::setTrackSound(trackedit::TrackId trackId, const MidiTrackSoundInfo& info)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    MidiTrackSound& sound = MidiTrackSound::Get(*track);
    if (trackSound(trackId) == info) {
        // Same sound picked again: only remember that the user chose it (not an undo step)
        sound.chosen = sound.chosen || info.chosen;
        return;
    }
    sound.chosen = info.chosen;
    sound.soundFont = info.soundFont;
    sound.bank = info.bank;
    sound.program = info.program;

    projectHistory()->pushHistoryState(muse::trc("miditrack", "Changed MIDI track sound"),
                                       //: Undo history entry name; shown after Undo and Redo in the Edit menu
                                       muse::trc("miditrack", "Change sound"));
    m_trackSoundChanged.send(trackId);
}

muse::async::Channel<au::trackedit::TrackId> Au3MidiTrackNotes::trackSoundChanged() const
{
    return m_trackSoundChanged;
}

double Au3MidiTrackNotes::trackVolumeDb(trackedit::TrackId trackId) const
{
    const NoteTrack* track = findNoteTrack(trackId);
    return track ? gainToDb(MidiTrackSound::Get(*track).volume.load()) : 0.0;
}

double Au3MidiTrackNotes::trackPan(trackedit::TrackId trackId) const
{
    const NoteTrack* track = findNoteTrack(trackId);
    return track ? MidiTrackSound::Get(*track).pan.load() : 0.0;
}

void Au3MidiTrackNotes::setTrackMix(trackedit::TrackId trackId, double volumeDb, double pan, bool completed)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    MidiTrackSound& sound = MidiTrackSound::Get(*track);
    sound.volume = static_cast<float>(dbToGain(volumeDb));
    sound.pan = static_cast<float>(std::clamp(pan, -1.0, 1.0));
    if (completed) {
        projectHistory()->pushHistoryState(muse::trc("miditrack", "Changed MIDI track volume/pan"),
                                           //: Undo history entry name; shown after Undo and Redo in the Edit menu
                                           muse::trc("miditrack", "Volume/Pan"),
                                           trackedit::UndoPushType::CONSOLIDATE);
    }
    m_trackSoundChanged.send(trackId);
}

// ---- pitch view

PitchView Au3MidiTrackNotes::pitchView(trackedit::TrackId trackId) const
{
    const auto it = m_pitchViews.find(trackId);
    if (it != m_pitchViews.end() && !it->second.fitAll) {
        return it->second;
    }
    return fitPitchView(notes(trackId));
}

void Au3MidiTrackNotes::setPitchView(trackedit::TrackId trackId, const PitchView& view)
{
    if (view.fitAll) {
        m_pitchViews.erase(trackId);
    } else {
        PitchView v = view;
        v.low = std::clamp(v.low, 0, MAX_PITCH);
        v.high = std::clamp(v.high, v.low, MAX_PITCH);
        m_pitchViews[trackId] = v;
    }
    m_pitchViewChanged.send(trackId);
}

muse::async::Channel<au::trackedit::TrackId> Au3MidiTrackNotes::pitchViewChanged() const
{
    return m_pitchViewChanged;
}

// ---- locks and following the project key/tempo

TrackLocks Au3MidiTrackNotes::trackLocks(trackedit::TrackId trackId) const
{
    const Au3Track* track = findTrack(trackId);
    if (!track) {
        return {};
    }
    const TrackMusicLocks& locks = TrackMusicLocks::Get(*track);
    return { locks.keyLocked, locks.tempoLocked };
}

void Au3MidiTrackNotes::setTrackLocks(trackedit::TrackId trackId, const TrackLocks& locks)
{
    Au3Track* track = findTrack(trackId);
    if (!track || trackLocks(trackId) == locks) {
        return;
    }
    TrackMusicLocks& stored = TrackMusicLocks::Get(*track);
    stored.keyLocked = locks.key;
    stored.tempoLocked = locks.tempo;
    projectHistory()->pushHistoryState(muse::trc("miditrack", "Changed track key/tempo lock"),
                                       //: Undo history entry name; shown after Undo and Redo in the Edit menu
                                       muse::trc("miditrack", "Track lock"));
    m_trackLocksChanged.send(trackId);
}

muse::async::Channel<au::trackedit::TrackId> Au3MidiTrackNotes::trackLocksChanged() const
{
    return m_trackLocksChanged;
}

TrackMusic Au3MidiTrackNotes::trackMusic(trackedit::TrackId trackId) const
{
    const Au3Track* track = findTrack(trackId);
    if (!track) {
        return {};
    }
    const TrackMusicLocks& m = TrackMusicLocks::Get(*track);
    return { m.trackTonic, m.trackMinor, m.trackTempo };
}

void Au3MidiTrackNotes::setTrackKey(trackedit::TrackId trackId, int tonic, bool minor)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track) {
        return;
    }
    TrackMusicLocks& m = TrackMusicLocks::Get(*track);
    tonic = (tonic >= 0 && tonic <= 11) ? tonic : -1;
    if (m.trackTonic == tonic && m.trackMinor == minor) {
        return;
    }
    // From the track's key (or the project's, or C major) to the new key (or back to the project's),
    // by relative major, as patterns are put into a key
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    const trackedit::MusicalKey projectKey = project ? project->musicalKey() : trackedit::MusicalKey {};
    const bool fromOwn = m.trackTonic >= 0;
    const bool toOwn = tonic >= 0;
    const int semitones = keyMoveSemitones(fromOwn ? m.trackTonic : projectKey.tonic, fromOwn ? m.trackMinor : projectKey.minor,
                                           toOwn ? tonic : projectKey.tonic, toOwn ? minor : projectKey.minor);
    if (semitones != 0 && !MidiTrackSound::Get(*track).isDrums()) {
        writeNotes(*track, transposeNotes(readNotes(*track), semitones));
    }
    m.trackTonic = tonic;
    m.trackMinor = minor;
    commit(trackId, muse::trc("miditrack", "Changed track key"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Track key"));
    m_trackLocksChanged.send(trackId);
}

void Au3MidiTrackNotes::setTrackTempo(trackedit::TrackId trackId, double tempo)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track || !(tempo >= 1.0 && tempo <= 999.0)) {
        return;
    }
    TrackMusicLocks& m = TrackMusicLocks::Get(*track);
    const double from = m.trackTempo > 0.0 ? m.trackTempo : beatGrid().tempo;
    if (std::abs(from - tempo) < 1e-9 && m.tempoLocked) {
        return;
    }
    MidiNotes notes = readNotes(*track);
    MidiRegions regions = readRegions(*track);
    scaleTiming(notes, regions, from, tempo);
    writeNotes(*track, notes);
    writeRegions(*track, regions);
    // A track with its own tempo keeps it when the project tempo changes
    m.trackTempo = tempo;
    m.tempoLocked = true;
    commit(trackId, muse::trc("miditrack", "Changed track tempo"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Track tempo"));
    m_trackLocksChanged.send(trackId);
}

bool Au3MidiTrackNotes::isTrackTempoLinked(trackedit::TrackId trackId) const
{
    const Au3Track* track = findTrack(trackId);
    return !track || !TrackMusicLocks::Get(*track).tempoLocked;
}

void Au3MidiTrackNotes::setTrackTempoLinked(trackedit::TrackId trackId, bool linked)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track || isTrackTempoLinked(trackId) == linked) {
        return;
    }
    TrackMusicLocks& m = TrackMusicLocks::Get(*track);
    const double projectTempo = beatGrid().tempo;
    if (linked) {
        // Back to the project tempo: re-time from the track's own tempo
        const double from = m.trackTempo > 0.0 ? m.trackTempo : projectTempo;
        if (std::abs(from - projectTempo) > 1e-9) {
            MidiNotes notes = readNotes(*track);
            MidiRegions regions = readRegions(*track);
            scaleTiming(notes, regions, from, projectTempo);
            writeNotes(*track, notes);
            writeRegions(*track, regions);
        }
        m.trackTempo = 0.0;
        m.tempoLocked = false;
    } else {
        // Keep the current tempo as the track's own
        m.trackTempo = projectTempo;
        m.tempoLocked = true;
    }
    commit(trackId, linked ? muse::trc("miditrack", "Linked track tempo to the project") : muse::trc("miditrack", "Unlinked track tempo"),
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Track tempo link"));
    m_trackLocksChanged.send(trackId);
}

void Au3MidiTrackNotes::subscribeToProjectEdits()
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project) {
        return;
    }
    project->musicalKeyEdited().onReceive(this, [this](const trackedit::MusicalKey& oldKey, const trackedit::MusicalKey& newKey) {
        followKeyChange(oldKey, newKey);
    }, muse::async::Asyncable::Mode::SetReplace);
    project->tempoEdited().onReceive(this, [this](double oldTempo, double newTempo, bool stretch) {
        followTempoChange(oldTempo, newTempo, stretch);
    }, muse::async::Asyncable::Mode::SetReplace);
}

void Au3MidiTrackNotes::followKeyChange(const trackedit::MusicalKey& oldKey, const trackedit::MusicalKey& newKey)
{
    // Choosing a key for a project that had none (or clearing it) only names the key: nothing moves.
    // (Patterns added to a project with no key set it to C major, so they move with later changes.)
    if (!oldKey.isSet() || !newKey.isSet()) {
        return;
    }
    shiftFollowingTracks(keyMoveSemitones(oldKey.tonic, oldKey.minor, newKey.tonic, newKey.minor), true);
}

bool Au3MidiTrackNotes::shiftFollowingTracks(int semitones, bool audio)
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (semitones == 0 || !project) {
        return false;
    }
    bool moved = false;
    for (const trackedit::Track& t : project->trackList()) {
        if (trackLocks(t.id).key) {
            continue;
        }
        if (t.type == trackedit::TrackType::Midi) {
            NoteTrack* track = findNoteTrack(t.id);
            if (!track || MidiTrackSound::Get(*track).isDrums()) {
                continue; // drum notes are instruments, not pitches
            }
            const MidiNotes notes = readNotes(*track);
            if (!canTranspose(notes, semitones)) {
                LOGW() << "MIDI track " << t.id << " not transposed by " << semitones << ": notes would leave the MIDI range";
                continue;
            }
            writeNotes(*track, transposeNotes(notes, semitones));
            TrackMusicLocks& m = TrackMusicLocks::Get(*track);
            m.trackTonic = shiftTonic(m.trackTonic, semitones); // its own key moves along
            notifyNotesChanged(t.id);
            m_trackLocksChanged.send(t.id);
            moved = true;
        } else if (audio && (t.type == trackedit::TrackType::Mono || t.type == trackedit::TrackType::Stereo)
                   && trackeditInteraction()) {
            // Audio follows through the clips' pitch shift (in cents)
            for (const trackedit::Clip& clip : project->clipList(t.id)) {
                trackeditInteraction()->changeClipPitch(clip.key, clip.pitch + semitones * 100);
                moved = true;
            }
        }
    }
    return moved;
}

bool Au3MidiTrackNotes::transposeTrack(trackedit::TrackId trackId, int semitones)
{
    NoteTrack* track = findNoteTrack(trackId);
    if (!track || semitones == 0 || MidiTrackSound::Get(*track).isDrums()) {
        return false;
    }
    const MidiNotes notes = readNotes(*track);
    if (!canTranspose(notes, semitones)) {
        return false;
    }
    writeNotes(*track, transposeNotes(notes, semitones));

    // Not whole octaves: the track is now in another key (its own; a key from the project becomes its own)
    if (semitones % 12 != 0) {
        TrackMusicLocks& m = TrackMusicLocks::Get(*track);
        const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
        const trackedit::MusicalKey projectKey = project ? project->musicalKey() : trackedit::MusicalKey {};
        if (m.trackTonic >= 0) {
            m.trackTonic = shiftTonic(m.trackTonic, semitones);
        } else if (projectKey.isSet()) {
            m.trackTonic = shiftTonic(projectKey.tonic, semitones);
            m.trackMinor = projectKey.minor;
        }
        m_trackLocksChanged.send(trackId);
    }

    const std::string name = semitones == 12 ? muse::trc("miditrack", "Track octave up")
                             : semitones == -12 ? muse::trc("miditrack", "Track octave down")
                             : muse::trc("miditrack", "Transposed track");
    commit(trackId, name,
           //: Undo history entry name; shown after Undo and Redo in the Edit menu
           muse::trc("miditrack", "Transpose"));
    return true;
}

bool Au3MidiTrackNotes::transposeProject(int semitones)
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project || semitones == 0) {
        return false;
    }
    if (semitones % 12 != 0 && project->musicalKey().isSet()) {
        // A new key: tracks (MIDI and audio) follow it and it's one undo step ("Key changed")
        trackedit::MusicalKey key = project->musicalKey();
        key.tonic = shiftTonic(key.tonic, semitones);
        project->setMusicalKey(key);
        return true;
    }
    // Whole octaves (MIDI only: an audio octave shift sounds wrong), or no project key
    if (!shiftFollowingTracks(semitones, semitones % 12 != 0)) {
        return false;
    }
    const std::string name = semitones == 12 ? muse::trc("miditrack", "Project octave up")
                             : semitones == -12 ? muse::trc("miditrack", "Project octave down")
                             : muse::trc("miditrack", "Transposed project");
    projectHistory()->pushHistoryState(name,
                                       //: Undo history entry name; shown after Undo and Redo in the Edit menu
                                       muse::trc("miditrack", "Transpose"));
    return true;
}

void Au3MidiTrackNotes::followTempoChange(double oldTempo, double newTempo, bool stretch)
{
    // Audio clips follow the tempo themselves ("stretch to match project tempo")
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!stretch || !project) {
        return;
    }
    for (const trackedit::Track& t : project->trackList()) {
        if (t.type != trackedit::TrackType::Midi || trackLocks(t.id).tempo) {
            continue;
        }
        NoteTrack* track = findNoteTrack(t.id);
        if (!track) {
            continue;
        }
        MidiNotes notes = readNotes(*track);
        MidiRegions regions = readRegions(*track);
        scaleTiming(notes, regions, oldTempo, newTempo);
        writeNotes(*track, notes);
        writeRegions(*track, regions);
        TrackMusicLocks& m = TrackMusicLocks::Get(*track);
        if (m.trackTempo > 0.0) {
            m.trackTempo *= newTempo / oldTempo; // its own tempo moves along
        }
        notifyNotesChanged(t.id);
        m_trackLocksChanged.send(t.id);
    }
}
