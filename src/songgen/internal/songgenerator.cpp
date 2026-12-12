/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator for the open project (ADR-0023)
*/
#include "songgenerator.h"

#include <chrono>

#include "framework/global/log.h"
#include "framework/global/translation.h"

#include "au3-label-track/LabelTrack.h"
#include "au3-project/Project.h"
#include "au3-track/Track.h"

#include "au3wrap/internal/domconverter.h"
#include "au3wrap/internal/wxtypes_convert.h"

#include "miditrack/miditracktypes.h"

using namespace au::songgen;

namespace {
//! The undo step's short name; also how a song made here is recognised as the latest step
std::string undoShortName()
{
    //: Undo history entry name; shown after Undo and Redo in the Edit menu
    return muse::trc("songgen", "Random song");
}
}

std::vector<au::miditrack::MidiPattern> SongGenerator::library() const
{
    return midiLibrary() ? midiLibrary()->patterns() : std::vector<au::miditrack::MidiPattern> {};
}

std::vector<std::string> SongGenerator::genres() const
{
    return songGenres(library());
}

ProjectMusic SongGenerator::projectMusic() const
{
    ProjectMusic music;
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project) {
        return music;
    }
    const au::trackedit::TimeSignature ts = project->timeSignature();
    if (ts.tempo > 0.0) {
        music.tempo = ts.tempo;
    }
    if (ts.upper > 0) {
        music.beatsPerBar = ts.upper;
    }
    if (ts.lower > 0) {
        music.beatUnit = ts.lower;
    }
    const au::trackedit::MusicalKey key = project->musicalKey();
    music.keyTonic = key.isSet() ? key.tonic : -1;
    music.keyMinor = key.minor;
    music.hasTracks = !project->trackIdList().empty();
    return music;
}

InstrumentNamer SongGenerator::namer() const
{
    // Names of the default SoundFont's presets (the one the song plays); General MIDI names otherwise
    const std::string path = midiLibrary() ? midiLibrary()->defaultSoundFont() : std::string();
    if (path.empty()) {
        return {};
    }
    auto it = m_presetNames.find(path);
    if (it == m_presetNames.end()) {
        std::map<std::pair<int, int>, std::string> names;
        for (const au::miditrack::SoundFontInstrument& i : midiLibrary()->instruments(path)) {
            names[{ i.bank, i.program }] = i.name;
        }
        it = m_presetNames.emplace(path, std::move(names)).first;
    }
    const auto* names = &it->second;
    return [names](int bank, int program) {
        const auto found = names->find({ bank, program });
        return found != names->end() ? found->second : std::string();
    };
}

SongPlan SongGenerator::plan(const SongOptions& options) const
{
    SongOptions o = options;
    o.project = projectMusic();
    return planSong(library(), o, namer());
}

muse::Ret SongGenerator::create(const SongPlan& givenPlan, const SongOptions& options, bool replaceLast)
{
    if (!givenPlan.ok) {
        return muse::make_ret(muse::Ret::Code::UnknownError, givenPlan.error);
    }
    const auto project = globalContext()->currentProject();
    const auto trackeditProject = globalContext()->currentTrackeditProject();
    if (!project || !trackeditProject || !midiTrackNotes() || !projectHistory()) {
        return muse::make_ret(muse::Ret::Code::InternalError);
    }
    if (patternActions()) {
        patternActions()->stopPreview();
    }

    SongPlan plan = givenPlan;
    if (replaceLast && canReplaceLast()) {
        projectHistory()->undo();
        if (options.useProjectMusic) {
            plan = this->plan(options); // the project's tempo and key may have changed back
            if (!plan.ok) {
                return muse::make_ret(muse::Ret::Code::UnknownError, plan.error);
            }
        }
    }

    au::miditrack::NewSong song;
    song.setTempo = plan.setTempo;
    song.tempo = plan.tempo;
    song.beatsPerBar = plan.beatsPerBar;
    song.beatUnit = plan.beatUnit;
    song.setKey = plan.setKey;
    song.keyTonic = plan.keyTonic;
    song.keyMinor = plan.keyMinor;
    song.humanize = options.humanize ? 0.5 : 0.0;
    song.seed = plan.seed;
    const double bar = plan.barSeconds();
    if (options.startAtPlayPosition && globalContext()->playbackState()) {
        song.startTime = std::max(0.0, au::miditrack::snapToGrid(globalContext()->playbackState()->playbackPosition(), bar));
    }
    // Patterns are C major / A minor material: into the key by its relative major
    const int transpose = au::miditrack::keyMoveSemitones(-1, false, plan.keyTonic, plan.keyMinor);

    for (const PlanTrack& t : plan.tracks) {
        au::miditrack::NewSongTrack track;
        track.name = t.name;
        track.sound.bank = t.bank;
        track.sound.program = t.program;
        track.sound.chosen = true; // keep it when patterns are added later
        track.volumeDb = t.volumeDb;
        track.pan = t.pan;
        const bool drums = t.bank == au::miditrack::DRUM_KIT_BANK;
        for (const PlanClip& c : t.clips) {
            au::miditrack::NewSongClip clip;
            clip.path = c.path;
            clip.name = c.label;
            clip.startBar = c.startBar;
            clip.bars = c.bars;
            clip.loopBars = c.loopBars;
            clip.transpose = drums ? 0 : transpose;
            clip.velocityScale = c.velocityScale;
            clip.fadeInBars = c.fadeInBars;
            clip.fadeOutBars = c.fadeOutBars;
            track.clips.push_back(std::move(clip));
        }
        song.tracks.push_back(std::move(track));
    }

    const muse::RetVal<std::vector<au::trackedit::TrackId> > built = midiTrackNotes()->buildSong(song);
    if (!built.ret || built.val.empty()) {
        projectHistory()->rollbackState(); // undo a tempo or key that was already set
        trackeditProject->reload();
        return built.ret ? muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("songgen", "No tracks could be made."))
                         : built.ret;
    }
    if (options.sectionLabels && plan.sections.size() > 1) {
        addSectionLabels(plan, song.startTime);
    }

    selectionController()->setSelectedTracks(built.val);
    trackNavigationController()->setFocus(au::trackedit::TrackFocus::track(built.val.front()));

    //: Undo history entry; %1 is the song's made-up title
    projectHistory()->pushHistoryState(muse::qtrc("songgen", "Created random song “%1”").arg(QString::fromStdString(plan.title))
                                       .toStdString(), undoShortName());

    m_lastProject = project.get();
    m_lastStateIndex = projectHistory()->currentStateIndex();
    m_lastTitle = plan.title;
    m_lastChanged.notify();
    LOGI() << "Random song \"" << plan.title << "\": " << plan.genre << ", " << plan.tempo << " BPM, " << plan.tracks.size()
           << " tracks, " << plan.totalBars() << " bars, seed " << plan.seed;
    return muse::make_ok();
}

void SongGenerator::addSectionLabels(const SongPlan& plan, double startTime)
{
    const auto project = globalContext()->currentProject();
    const auto trackeditProject = globalContext()->currentTrackeditProject();
    if (!project || !trackeditProject) {
        return;
    }
    auto* au3Project = reinterpret_cast<AudacityProject*>(project->au3ProjectPtr());
    auto& tracks = TrackList::Get(*au3Project);
    LabelTrack* labels = LabelTrack::Create(tracks, au3::wxFromString(muse::String::fromStdString(plan.title)));
    if (!labels) {
        return;
    }
    const double bar = plan.barSeconds();
    for (const PlanSection& s : plan.sections) {
        const double t0 = startTime + s.startBar * bar;
        const double t1 = t0 + s.bars * bar;
        labels->AddLabel(SelectedRegion(t0, t1), au3::wxFromString(muse::String::fromStdString(sectionLabel(plan, s))));
    }
    trackeditProject->notifyAboutTrackAdded(au3::DomConverter::labelTrack(labels));
}

muse::Ret SongGenerator::createTrueRandom()
{
    SongOptions options = randomOptions(newSeed(), genres());
    const ProjectMusic music = projectMusic();
    // A project with tracks keeps its tempo and key, and the song goes at the play position
    options.useProjectMusic = music.hasTracks;
    options.startAtPlayPosition = music.hasTracks;
    const SongPlan p = plan(options);
    const muse::Ret ret = create(p, options, false);
    if (!ret && interactive() && !ret.text().empty()) {
        interactive()->error(muse::trc("songgen", "Couldn't make a song"), ret.text());
    }
    return ret;
}

bool SongGenerator::canReplaceLast() const
{
    const auto project = globalContext() ? globalContext()->currentProject() : nullptr;
    if (!project || project.get() != m_lastProject || !projectHistory() || !projectHistory()->undoAvailable()) {
        return false;
    }
    return projectHistory()->currentStateIndex() == m_lastStateIndex
           && projectHistory()->topMostUndoActionName().str.toStdString() == undoShortName();
}

std::string SongGenerator::lastTitle() const
{
    return m_lastTitle;
}

muse::async::Notification SongGenerator::lastChanged() const
{
    return m_lastChanged;
}

uint64_t SongGenerator::newSeed()
{
    const auto now = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    return mixSeed(now + 0x9E3779B97F4A7C15ull * ++m_seedCounter);
}
