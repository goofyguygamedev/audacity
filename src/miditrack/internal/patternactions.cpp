/*
* Audacity: A Digital Audio Editor
*
* daw/main: adding and previewing preset patterns, shared by the MIDI header and the Library panel
*/
#include "patternactions.h"

#include "framework/global/log.h"
#include "framework/global/translation.h"

#include "au3-note-track/NoteTrackSynth.h"

#include "../miditracktypes.h"

using namespace au::miditrack;

namespace {
//! "Funk & Soul › Drums › Tight groove": the name a pattern's loop box shows in its menu
std::string patternLabel(const MidiPattern& pattern)
{
    std::string label = pattern.category;
    for (const std::string& part : { pattern.kind, pattern.name }) {
        if (!part.empty()) {
            label += (label.empty() ? "" : " › ") + part;
        }
    }
    return label;
}
}

int PatternActions::transposeFor(trackedit::TrackId trackId) const
{
    // Patterns are C major / A minor material: into the track's own key, else the project's (by relative major)
    if (midiTrackNotes() && trackId != trackedit::INVALID_TRACK) {
        const TrackMusic own = midiTrackNotes()->trackMusic(trackId);
        if (own.tonic >= 0) {
            return keyMoveSemitones(-1, false, own.tonic, own.minor);
        }
    }
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    const trackedit::MusicalKey key = project ? project->musicalKey() : trackedit::MusicalKey {};
    return keyMoveSemitones(-1, false, key.tonic, key.minor);
}

bool PatternActions::playsSample(trackedit::TrackId trackId) const
{
    if (!midiTrackNotes() || !midiLibrary() || trackId == trackedit::INVALID_TRACK) {
        return false;
    }
    const std::string stored = midiTrackNotes()->trackSound(trackId).soundFont;
    return !stored.empty() && midiLibrary()->sampledInstrument(midiLibrary()->resolveSoundFont(stored)).has_value();
}

bool PatternActions::soundIsPicked(trackedit::TrackId trackId) const
{
    if (!midiTrackNotes() || trackId == trackedit::INVALID_TRACK) {
        return false;
    }
    const MidiTrackSoundInfo sound = midiTrackNotes()->trackSound(trackId);
    return sound.chosen || !sound.soundFont.empty() || playsSample(trackId);
}

std::string PatternActions::previewSoundFont(trackedit::TrackId trackId) const
{
    if (!midiLibrary()) {
        return {};
    }
    const bool picked = soundIsPicked(trackId);
    return midiLibrary()->resolveSoundFont(picked ? midiTrackNotes()->trackSound(trackId).soundFont : std::string());
}

muse::Ret PatternActions::insertPattern(trackedit::TrackId trackId, const MidiPattern& pattern, double atTime)
{
    if (!midiTrackNotes() || trackId == trackedit::INVALID_TRACK) {
        return muse::make_ret(muse::Ret::Code::InternalError);
    }
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    const bool drums = isDrumPattern(pattern);
    // In a project with no key (and a track without its own) name C major, so a key picked later moves this
    // pattern along with everything added after it
    if (!drums && project && !project->musicalKey().isSet() && midiTrackNotes()->trackMusic(trackId).tonic < 0) {
        project->setMusicalKey(trackedit::MusicalKey { 0, false });
    }
    const int transpose = drums ? 0 : transposeFor(trackId);

    // With no sound picked by the user, the track gets the sound the pattern's preview plays
    const MidiTrackSoundInfo current = midiTrackNotes()->trackSound(trackId);
    const bool hasNotes = !midiTrackNotes()->notes(trackId).empty();
    if (takesPatternSound(current, playsSample(trackId), hasNotes)) {
        const PatternPreviewSound suited = patternPreviewSound(pattern);
        MidiTrackSoundInfo sound;   // default SoundFont, not marked as picked
        sound.bank = suited.bank;
        sound.program = suited.program;
        midiTrackNotes()->setTrackSound(trackId, sound);
    }
    return midiTrackNotes()->insertMidiFile(trackId, muse::io::path_t(pattern.path), atTime, transpose, patternLabel(pattern));
}

bool PatternActions::startPreview(trackedit::TrackId trackId, const MidiPattern& pattern)
{
    if (!midiTrackNotes() || !midiLibrary()) {
        stopPreview();
        return false;
    }
    const int transpose = isDrumPattern(pattern) ? 0 : transposeFor(trackId);
    muse::Ret ret;
    double loop = 0.0;
    const MidiNotes notes = midiTrackNotes()->patternNotes(muse::io::path_t(pattern.path), transpose, loop, ret);
    if (!ret) {
        stopPreview();
        return false;
    }
    std::vector<notetracksynth::LiveSynth::PreviewNote> previewNotes;
    previewNotes.reserve(notes.size());
    for (const MidiNote& n : notes) {
        previewNotes.push_back({ n.startTime, n.startTime + n.duration, n.pitch, n.velocity });
    }

    const bool picked = soundIsPicked(trackId);
    const PatternPreviewSound ideal = patternPreviewSound(pattern);
    const MidiTrackSoundInfo sound = picked ? midiTrackNotes()->trackSound(trackId) : MidiTrackSoundInfo {};
    const std::string soundFont = previewSoundFont(trackId);
    if (!notetracksynth::LiveSynth::Get().StartPreview(soundFont, picked ? sound.bank : ideal.bank,
                                                        picked ? sound.program : ideal.program, previewNotes, loop)) {
        LOGW() << "Couldn't preview the pattern " << pattern.path << " with " << soundFont;
        stopPreview();
        return false;
    }
    m_previewing = pattern.path;
    m_previewChanged.notify();
    return true;
}

void PatternActions::stopPreview()
{
    if (m_previewing.empty()) {
        return;
    }
    notetracksynth::LiveSynth::Get().StopPreview();
    m_previewing.clear();
    m_previewChanged.notify();
}

void PatternActions::preparePreview(trackedit::TrackId trackId)
{
    // Loading a big SoundFont takes a moment: start now, so the first play button plays at once
    notetracksynth::LiveSynth::Get().PreparePreview(previewSoundFont(trackId));
}

bool PatternActions::startSoundPreview(const std::string& soundFontPath, int bank, int program)
{
    double loop = 0.0;
    std::vector<notetracksynth::LiveSynth::PreviewNote> notes;
    for (const SoundPreviewNote& n : soundPreviewNotes(bank == DRUM_KIT_BANK, loop)) {
        notes.push_back({ n.start, n.end, n.pitch, n.velocity });
    }
    if (soundFontPath.empty() || !notetracksynth::LiveSynth::Get().StartPreview(soundFontPath, bank, program, notes, loop)) {
        LOGW() << "Couldn't preview " << bank << ":" << program << " of " << soundFontPath;
        stopPreview();
        return false;
    }
    m_previewing = soundPreviewKey(soundFontPath, bank, program);
    m_previewChanged.notify();
    return true;
}

void PatternActions::prepareSoundPreview(const std::string& soundFontPath)
{
    if (!soundFontPath.empty()) {
        notetracksynth::LiveSynth::Get().PreparePreview(soundFontPath);
    }
}

std::string PatternActions::previewingPattern() const
{
    return m_previewing;
}

muse::async::Notification PatternActions::previewChanged() const
{
    return m_previewChanged;
}

void PatternActions::requestLibraryGenre(const std::string& genre)
{
    m_libraryGenreRequest = genre;
    m_libraryGenreRequested.notify();
}

std::optional<std::string> PatternActions::takeLibraryGenreRequest()
{
    std::optional<std::string> request;
    request.swap(m_libraryGenreRequest);
    return request;
}

muse::async::Notification PatternActions::libraryGenreRequested() const
{
    return m_libraryGenreRequested;
}
