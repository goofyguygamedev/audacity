/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "miditrackitem.h"

#include "miditrack/miditrackcommands.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include <QFileInfo>
#include <QVariantMap>

#include "framework/global/translation.h"
#include "framework/global/log.h"

#include "au3-note-track/NoteTrackSynth.h"

using namespace au::projectscene;
using namespace au::miditrack;

namespace {
constexpr int DRUM_BANK = au::miditrack::DRUM_KIT_BANK;

// Menu item ids of the pattern and instrument pickers
const QString LOAD_MIDI_FILE_ID("load-midi-file");
const QString PATTERN_ID_PREFIX("pattern:");
const QString INSTRUMENT_ID_PREFIX("instrument:");
const QString SAMPLE_ID_PREFIX("sample:"); // daw/main: instruments made from audio
const QString EDIT_SAMPLE_ID("edit-sample");
const QString MANAGE_SAMPLES_ID("manage-samples");

QVariantMap entry(const QString& text, const QVariant& value)
{
    return QVariantMap { { "text", text }, { "value", value } };
}

QVariantMap menuItem(const QString& id, const QString& title)
{
    return QVariantMap { { "id", id }, { "title", title }, { "enabled", true } };
}

//! The id's number after the prefix, or -1
int menuItemIndex(const QString& itemId, const QString& prefix)
{
    if (!itemId.startsWith(prefix)) {
        return -1;
    }
    bool ok = false;
    const int index = itemId.mid(prefix.size()).toInt(&ok);
    return ok ? index : -1;
}

}

QString au::projectscene::instrumentFamilyName(au::miditrack::InstrumentFamily family)
{
    using F = au::miditrack::InstrumentFamily;
    switch (family) {
    //: Instrument family (General MIDI) in a MIDI track's instrument picker
    case F::Piano: return muse::qtrc("projectscene", "Piano");
    //: Instrument family (General MIDI): celesta, glockenspiel, vibraphone, marimba, bells…
    case F::ChromaticPercussion: return muse::qtrc("projectscene", "Chromatic Percussion");
    //: Instrument family (General MIDI)
    case F::Organ: return muse::qtrc("projectscene", "Organ");
    //: Instrument family (General MIDI)
    case F::Guitar: return muse::qtrc("projectscene", "Guitar");
    //: Instrument family (General MIDI)
    case F::Bass: return muse::qtrc("projectscene", "Bass");
    //: Instrument family (General MIDI)
    case F::Strings: return muse::qtrc("projectscene", "Strings");
    //: Instrument family (General MIDI): string ensembles, choirs, orchestra hit
    case F::Ensemble: return muse::qtrc("projectscene", "Ensemble & Choir");
    //: Instrument family (General MIDI)
    case F::Brass: return muse::qtrc("projectscene", "Brass");
    //: Instrument family (General MIDI): saxophones, oboe, bassoon, clarinet
    case F::Reed: return muse::qtrc("projectscene", "Reed");
    //: Instrument family (General MIDI): flutes, recorder, pan flute, whistle
    case F::Pipe: return muse::qtrc("projectscene", "Pipe & Flute");
    //: Instrument family (General MIDI)
    case F::SynthLead: return muse::qtrc("projectscene", "Synth Lead");
    //: Instrument family (General MIDI)
    case F::SynthPad: return muse::qtrc("projectscene", "Synth Pad");
    //: Instrument family (General MIDI): synth effects such as rain, soundtrack, crystal
    case F::SynthEffects: return muse::qtrc("projectscene", "Synth FX");
    //: Instrument family (General MIDI): sitar, banjo, shamisen, koto, bagpipe…
    case F::Ethnic: return muse::qtrc("projectscene", "Ethnic");
    //: Instrument family (General MIDI): tinkle bell, steel drums, woodblock, taiko…
    case F::Percussive: return muse::qtrc("projectscene", "Percussive");
    //: Instrument family (General MIDI): guitar fret noise, seashore, bird, telephone…
    case F::SoundEffects: return muse::qtrc("projectscene", "Sound FX");
    //: Drum kits (bank 128) in a MIDI track's instrument picker
    case F::DrumKits: return muse::qtrc("projectscene", "Drum Kits");
    }
    return QString();
}

namespace {

QString patternKindName(const std::string& kind)
{
    const std::string lower = au::miditrack::toLower(kind);
    //: Kind of a preset MIDI pattern, shown before its name in the pattern picker
    if (lower == "drums") { return muse::qtrc("projectscene", "Drums"); }
    //: Kind of a preset MIDI pattern, shown before its name in the pattern picker
    if (lower == "bass") { return muse::qtrc("projectscene", "Bass"); }
    //: Kind of a preset MIDI pattern, shown before its name in the pattern picker
    if (lower == "chords") { return muse::qtrc("projectscene", "Chords"); }
    //: Kind of a preset MIDI pattern (singular), shown before its name in the pattern picker
    if (lower == "melodies") { return muse::qtrc("projectscene", "Melody"); }
    //: Kind of a preset MIDI pattern (singular), shown before its name in the pattern picker
    if (lower == "arpeggios") { return muse::qtrc("projectscene", "Arpeggio"); }
    return QString::fromStdString(kind);
}

QString baseName(const std::string& fileName)
{
    return QFileInfo(QString::fromStdString(fileName)).completeBaseName();
}

}

MidiTrackItem::MidiTrackItem(QObject* parent)
    : TrackItem(parent)
{
}

MidiTrackItem::~MidiTrackItem()
{
    stopPatternPreview();
}

void MidiTrackItem::init(const trackedit::Track& track)
{
    TrackItem::init(track);

    if (trackPlaybackControl()) {
        trackPlaybackControl()->muteOrSoloChanged().onReceive(this, [this](long id) {
            if (id == trackId()) {
                emit soloChanged();
                emit mutedChanged();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
    }

    if (trackInputs()) {
        trackInputs()->trackInputChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == trackId()) {
                emit armedChanged();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
    }

    if (midiInputDevices()) {
        midiInputDevices()->devicesChanged().onNotify(this, [this]() {
            emit inputDevicesChanged();
        }, muse::async::Asyncable::Mode::SetReplace);
        midiInputDevices()->currentDeviceChanged().onNotify(this, [this]() {
            emit inputDevicesChanged();
        }, muse::async::Asyncable::Mode::SetReplace);
    }

    if (midiTrackNotes()) {
        midiTrackNotes()->trackSoundChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == trackId() || id == trackedit::INVALID_TRACK) {
                m_sound = midiTrackNotes()->trackSound(trackId());
                updateInstruments();
                emit soundChanged();
                emit mixChanged();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
        m_sound = midiTrackNotes()->trackSound(trackId());
    }

    if (midiTrackNotes()) {
        midiTrackNotes()->pitchViewChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == trackId()) {
                emit pitchViewChanged();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
        midiTrackNotes()->trackLocksChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == trackId() || id == trackedit::INVALID_TRACK) {
                emit locksChanged();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
        // The project key/tempo show in "Project key (…)" and the BPM box
        if (const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr) {
            project->musicalKeyChanged().onReceive(this, [this](const au::trackedit::MusicalKey&) { emit locksChanged(); },
                                                   muse::async::Asyncable::Mode::SetReplace);
            project->timeSignatureChanged().onReceive(this, [this](const trackedit::TimeSignature&) { emit locksChanged(); },
                                                      muse::async::Asyncable::Mode::SetReplace);
        }
    }

    if (midiLibrary()) {
        midiLibrary()->soundFontsChanged().onNotify(this, [this]() {
            updateInstruments();
            emit soundChanged();
        }, muse::async::Asyncable::Mode::SetReplace);
        m_patterns = midiLibrary()->patterns();
    }

    updateInstruments();

    emit soloChanged();
    emit mutedChanged();
    emit armedChanged();
    emit soundChanged();
    emit mixChanged();
    emit patternsChanged();
    emit inputDevicesChanged();
}

// ---- volume / pan

namespace {
constexpr float PAN_SCALE = 100.f;
}

float MidiTrackItem::volumeLevel() const
{
    return midiTrackNotes() ? static_cast<float>(midiTrackNotes()->trackVolumeDb(trackId())) : 0.f;
}

void MidiTrackItem::setVolumeLevel(float volumeLevel, bool completed)
{
    if (midiTrackNotes()) {
        midiTrackNotes()->setTrackMix(trackId(), volumeLevel, midiTrackNotes()->trackPan(trackId()), completed);
    }
}

int MidiTrackItem::pan() const
{
    return midiTrackNotes() ? static_cast<int>(std::lround(midiTrackNotes()->trackPan(trackId()) * PAN_SCALE)) : 0;
}

void MidiTrackItem::setPan(int pan, bool completed)
{
    if (midiTrackNotes()) {
        midiTrackNotes()->setTrackMix(trackId(), midiTrackNotes()->trackVolumeDb(trackId()), pan / PAN_SCALE, completed);
    }
}

// ---- mute / solo / arm

bool MidiTrackItem::solo() const
{
    return trackPlaybackControl() && trackPlaybackControl()->solo(trackId());
}

void MidiTrackItem::setSolo(bool solo)
{
    const bool exclusive = application()->keyboardModifiers().testFlag(Qt::ShiftModifier);
    trackPlaybackControl()->setSolo(trackId(), solo, exclusive);
}

bool MidiTrackItem::muted() const
{
    return trackPlaybackControl() && trackPlaybackControl()->muted(trackId());
}

void MidiTrackItem::setMuted(bool muted)
{
    const bool exclusive = application()->keyboardModifiers().testFlag(Qt::ShiftModifier);
    trackPlaybackControl()->setMuted(trackId(), muted, exclusive);
}

bool MidiTrackItem::armed() const
{
    return trackInputs() && trackInputs()->isArmed(trackId());
}

void MidiTrackItem::setArmed(bool armed)
{
    if (trackInputs()) {
        trackInputs()->setArmed(trackId(), armed);
    }
}

// ---- sound

void MidiTrackItem::updateInstruments()
{
    if (!midiLibrary()) {
        return;
    }
    m_samples = midiLibrary()->sampledInstruments();
    std::string path = midiLibrary()->resolveSoundFont(m_sound.soundFont);
    m_currentSample = -1;
    for (size_t i = 0; i < m_samples.size(); ++i) {
        if (m_samples[i].path == path) {
            m_currentSample = static_cast<int>(i);
        }
    }
    // A sampled instrument has a single preset: the picker keeps offering the default SoundFont's
    if (m_currentSample >= 0 || midiLibrary()->sampledInstrument(path)) {
        path = midiLibrary()->defaultSoundFont();
    }
    if (path == m_instrumentsPath) {
        return;
    }
    m_instrumentsPath = path;
    m_instruments = path.empty() ? std::vector<SoundFontInstrument> {} : midiLibrary()->instruments(path);
}

QVariantList MidiTrackItem::soundFonts() const
{
    QVariantList result;
    if (!midiLibrary()) {
        return result;
    }
    const auto library = midiLibrary()->soundFonts();
    const std::string def = midiLibrary()->defaultSoundFont();

    result << entry(def.empty()
                    //: Sound dropdown of a MIDI track when no SoundFont is installed
                    ? muse::qtrc("projectscene", "No sound installed")
                    //: Sound dropdown entry of a MIDI track: the default SoundFont; %1 is its name
                    : muse::qtrc("projectscene", "Default (%1)").arg(baseName(QFileInfo(QString::fromStdString(def)).fileName().toStdString())),
                    QString());
    for (const SoundFontFile& f : library) {
        result << entry(baseName(f.name), QString::fromStdString(f.name));
    }
    // A SoundFont outside the library (an older project, or a moved file)
    if (!m_sound.soundFont.empty() && soundFontIndex() == static_cast<int>(library.size()) + 1) {
        result << entry(baseName(QFileInfo(QString::fromStdString(m_sound.soundFont)).fileName().toStdString()),
                        QString::fromStdString(m_sound.soundFont));
    }
    //: Last entry of a MIDI track's sound dropdown: add a .sf2/.sf3 file to the library
    result << entry(muse::qtrc("projectscene", "Load sound file…"), QString("load"));
    return result;
}

int MidiTrackItem::soundFontIndex() const
{
    if (m_sound.soundFont.empty() || !midiLibrary()) {
        return 0;
    }
    const auto library = midiLibrary()->soundFonts();
    for (size_t i = 0; i < library.size(); ++i) {
        if (toLower(library[i].name) == toLower(m_sound.soundFont) || library[i].path == m_sound.soundFont) {
            return static_cast<int>(i) + 1;
        }
    }
    return static_cast<int>(library.size()) + 1;
}

void MidiTrackItem::chooseSoundFont(int index)
{
    if (!midiLibrary() || !midiTrackNotes()) {
        return;
    }
    const auto library = midiLibrary()->soundFonts();
    const int customEntries = (!m_sound.soundFont.empty() && soundFontIndex() == static_cast<int>(library.size()) + 1) ? 1 : 0;
    const int loadIndex = static_cast<int>(library.size()) + 1 + customEntries;

    if (index == loadIndex) {
        loadSoundFontFile();
        emit soundChanged(); // put the dropdown back on the current sound
        return;
    }

    MidiTrackSoundInfo sound = m_sound;
    if (index == 0) {
        sound.soundFont.clear();
    } else if (index >= 1 && index <= static_cast<int>(library.size())) {
        sound.soundFont = library[index - 1].name;
    } else {
        return;
    }
    sound.chosen = true;
    midiTrackNotes()->setTrackSound(trackId(), sound);
}

void MidiTrackItem::loadSoundFontFile()
{
    if (!interactive() || !midiLibrary() || !midiTrackNotes()) {
        return;
    }
    const muse::io::path_t path = interactive()->selectOpeningFileSync(
        muse::trc("projectscene", "Load sound file"), muse::io::path_t(),
        //: File dialog filter for SoundFont instrument files
        { muse::trc("projectscene", "SoundFonts") + " (*.sf2 *.sf3)" });
    if (path.empty()) {
        return;
    }
    const muse::Ret ret = midiLibrary()->importSoundFont(path);
    if (!ret) {
        interactive()->error(muse::trc("projectscene", "Couldn't add the sound file"), ret.text());
        return;
    }
    MidiTrackSoundInfo sound = m_sound;
    sound.soundFont = QFileInfo(path.toQString()).fileName().toStdString();
    sound.bank = m_sound.bank == DRUM_BANK ? DRUM_BANK : 0;
    sound.program = 0;
    sound.chosen = true;
    midiTrackNotes()->setTrackSound(trackId(), sound);
}

QVariantList MidiTrackItem::instrumentMenu() const
{
    QVariantList result;
    const int current = m_currentSample >= 0 ? -1 : instrumentIndex();

    // Instruments made from audio: in a premade category they lead that family's submenu
    auto sampleItems = [this](const std::function<bool(const SampledInstrument&)>& inFolder, bool& containsCurrent) {
        QVariantList items;
        for (size_t i = 0; i < m_samples.size(); ++i) {
            if (!inFolder(m_samples[i])) {
                continue;
            }
            QVariantMap item = menuItem(SAMPLE_ID_PREFIX + QString::number(i), QString::fromStdString(m_samples[i].name));
            item["selectable"] = true;
            item["selected"] = static_cast<int>(i) == m_currentSample;
            containsCurrent = containsCurrent || static_cast<int>(i) == m_currentSample;
            items << item;
        }
        return items;
    };

    const std::vector<InstrumentGroup> groups = groupInstruments(m_instruments);
    for (int f = 0; f < INSTRUMENT_FAMILY_COUNT; ++f) {
        const auto familyId = static_cast<InstrumentFamily>(f);
        const auto group = std::find_if(groups.begin(), groups.end(), [&](const InstrumentGroup& g) { return g.family == familyId; });
        bool containsCurrent = false;
        QVariantList subitems = sampleItems([&](const SampledInstrument& s) { return familyForSampleFolder(s.category) == familyId; },
                                            containsCurrent);
        if (!subitems.isEmpty() && group != groups.end()) {
            subitems << QVariantMap(); // separator
        }
        if (group == groups.end()) {
            if (subitems.isEmpty()) {
                continue;
            }
        } else {
            for (const size_t i : group->instruments) {
                QVariantMap item = menuItem(INSTRUMENT_ID_PREFIX + QString::number(i), QString::fromStdString(m_instruments[i].name));
                item["selectable"] = true;
                item["selected"] = static_cast<int>(i) == current;
                containsCurrent = containsCurrent || static_cast<int>(i) == current;
                subitems << item;
            }
        }
        QVariantMap family = menuItem("family:" + QString::number(f), instrumentFamilyName(familyId));
        family["selectable"] = true;
        family["selected"] = containsCurrent;
        family["subitems"] = subitems;
        result << family;
    }

    // Custom folders of sampled instruments, after the families
    std::vector<std::string> customFolders;
    for (const SampledInstrument& s : m_samples) {
        if (!familyForSampleFolder(s.category)
            && std::find(customFolders.begin(), customFolders.end(), s.category) == customFolders.end()) {
            customFolders.push_back(s.category);
        }
    }
    if (!customFolders.empty() && !result.isEmpty()) {
        result << QVariantMap(); // separator
    }
    for (const std::string& folder : customFolders) {
        bool containsCurrent = false;
        const QVariantList subitems = sampleItems([&](const SampledInstrument& s) { return s.category == folder; }, containsCurrent);
        QVariantMap item = menuItem("folder:" + QString::fromStdString(folder), QString::fromStdString(folder));
        item["selectable"] = true;
        item["selected"] = containsCurrent;
        item["subitems"] = subitems;
        result << item;
    }

    if (result.isEmpty()) {
        //: Instrument picker when the SoundFont couldn't be read
        QVariantMap none = menuItem("none", muse::qtrc("projectscene", "No instruments"));
        none["enabled"] = false;
        result << none;
    }

    // Managing instruments made from audio
    result << QVariantMap(); // separator
    if (m_currentSample >= 0) {
        const SampledInstrument& sample = m_samples[static_cast<size_t>(m_currentSample)];
        //: Instrument picker: re-open the sampler on the track's sampled instrument; %1 is its name
        QVariantMap edit = menuItem(EDIT_SAMPLE_ID, muse::qtrc("projectscene", "Edit “%1”…").arg(QString::fromStdString(sample.name)));
        edit["enabled"] = sample.editable;
        result << edit;
    }
    //: Instrument picker: open the list of instruments made from audio (rename, move, edit, delete)
    result << menuItem(MANAGE_SAMPLES_ID, muse::qtrc("projectscene", "Manage sampled instruments…"));
    return result;
}

QString MidiTrackItem::instrumentName() const
{
    if (m_currentSample >= 0) {
        return QString::fromStdString(m_samples[static_cast<size_t>(m_currentSample)].name);
    }
    const int index = instrumentIndex();
    if (index < 0) {
        //: Instrument picker when the SoundFont couldn't be read
        return muse::qtrc("projectscene", "No instruments");
    }
    const auto& inst = m_instruments[index];
    const QString name = QString::fromStdString(inst.name);
    return inst.bank == DRUM_BANK
           //: Instrument picker of a MIDI track showing a drum kit; %1 is the kit's name
           ? muse::qtrc("projectscene", "Drums: %1").arg(name)
           : name;
}

int MidiTrackItem::instrumentIndex() const
{
    for (size_t i = 0; i < m_instruments.size(); ++i) {
        if (m_instruments[i].bank == m_sound.bank && m_instruments[i].program == m_sound.program) {
            return static_cast<int>(i);
        }
    }
    return m_instruments.empty() ? -1 : 0;
}

void MidiTrackItem::handleInstrumentMenuItem(const QString& itemId)
{
    if (itemId == EDIT_SAMPLE_ID || itemId == MANAGE_SAMPLES_ID) {
        if (!interactive()) {
            return;
        }
        const std::string path = m_currentSample >= 0 ? m_samples[static_cast<size_t>(m_currentSample)].path : std::string();
        if (itemId == EDIT_SAMPLE_ID && !path.empty()) {
            muse::UriQuery query { muse::Uri(MIDITRACK_SAMPLE_TO_INSTRUMENT_URI) };
            query.addParam("editPath", muse::Val(path));
            interactive()->open(query);
        } else {
            muse::UriQuery query { muse::Uri(MIDITRACK_SAMPLED_INSTRUMENTS_URI) };
            query.addParam("path", muse::Val(path));
            interactive()->open(query);
        }
        return;
    }
    const int sample = menuItemIndex(itemId, SAMPLE_ID_PREFIX);
    if (sample >= 0) {
        if (midiTrackNotes() && midiLibrary() && sample < static_cast<int>(m_samples.size())) {
            MidiTrackSoundInfo sound;
            sound.soundFont = midiLibrary()->storedNameFor(m_samples[static_cast<size_t>(sample)].path);
            sound.chosen = true;
            midiTrackNotes()->setTrackSound(trackId(), sound);
        }
        return;
    }
    chooseInstrument(menuItemIndex(itemId, INSTRUMENT_ID_PREFIX));
}

void MidiTrackItem::chooseInstrument(int index)
{
    if (!midiTrackNotes() || index < 0 || index >= static_cast<int>(m_instruments.size())) {
        return;
    }
    MidiTrackSoundInfo sound = m_sound;
    if (m_currentSample >= 0) {
        sound.soundFont.clear(); // from a sampled instrument back to the default SoundFont's presets
    }
    sound.bank = m_instruments[index].bank;
    sound.program = m_instruments[index].program;
    sound.chosen = true;
    midiTrackNotes()->setTrackSound(trackId(), sound);
}

// ---- patterns

QVariantList MidiTrackItem::patternMenu() const
{
    QVariantList result;
    //: Pattern picker entry: replace the track's notes with a .mid file
    result << menuItem(LOAD_MIDI_FILE_ID, muse::qtrc("projectscene", "Load MIDI file…"));
    const auto groups = groupPatterns(m_patterns);
    if (!groups.empty()) {
        result << QVariantMap(); // separator
    }
    for (const PatternGroup& group : groups) {
        QVariantList subitems;
        std::string previousKind;
        for (const size_t i : group.patterns) {
            const MidiPattern& pattern = m_patterns[i];
            if (!subitems.isEmpty() && toLower(pattern.kind) != toLower(previousKind)) {
                subitems << QVariantMap(); // separator between kinds
            }
            previousKind = pattern.kind;
            const QString name = QString::fromStdString(pattern.name);
            QVariantMap item = menuItem(PATTERN_ID_PREFIX + QString::number(i), pattern.kind.empty()
                                        ? name
                                        //: Pattern picker entry; %1 is the kind (Drums, Bass, Chords, Melody, Arpeggio), %2 the pattern name
                                        : muse::qtrc("projectscene", "%1: %2").arg(patternKindName(pattern.kind), name));
            item["preview"] = true; // a play button on the item's right (PreviewMenu)
            subitems << item;
        }
        QVariantMap genre = menuItem("genre:" + QString::fromStdString(group.category), QString::fromStdString(group.category));
        genre["subitems"] = subitems;
        result << genre;
    }
    return result;
}

void MidiTrackItem::handlePatternMenuItem(const QString& itemId)
{
    if (itemId == LOAD_MIDI_FILE_ID) {
        loadMidiFile();
        return;
    }
    const int index = menuItemIndex(itemId, PATTERN_ID_PREFIX);
    if (index >= 0 && index < static_cast<int>(m_patterns.size())) {
        stopPatternPreview();
        insertPattern(m_patterns[index]);
    }
}

QString MidiTrackItem::previewingPatternId() const
{
    return m_previewingPatternId;
}

void MidiTrackItem::togglePatternPreview(const QString& itemId)
{
    const int index = menuItemIndex(itemId, PATTERN_ID_PREFIX);
    if (itemId == m_previewingPatternId || index < 0 || index >= static_cast<int>(m_patterns.size())
        || !midiTrackNotes() || !midiLibrary()) {
        stopPatternPreview();
        return;
    }
    const MidiPattern& pattern = m_patterns[static_cast<size_t>(index)];

    // The pattern as "Add" would put it on the track: at the project tempo, in the project key
    const int transpose = isDrumPattern(pattern) ? 0 : patternTranspose();
    muse::Ret ret;
    double loop = 0.0;
    const MidiNotes notes = midiTrackNotes()->patternNotes(muse::io::path_t(pattern.path), transpose, loop, ret);
    if (!ret) {
        stopPatternPreview();
        return;
    }
    std::vector<notetracksynth::LiveSynth::PreviewNote> previewNotes;
    previewNotes.reserve(notes.size());
    for (const MidiNote& n : notes) {
        previewNotes.push_back({ n.startTime, n.startTime + n.duration, n.pitch, n.velocity });
    }

    // A sound the user picked plays the pattern as the track would; otherwise one that suits it
    const bool picked = trackSoundIsPicked();
    const std::string soundFont = previewSoundFont();
    const PatternPreviewSound ideal = patternPreviewSound(pattern);
    const int bank = picked ? m_sound.bank : ideal.bank;
    const int program = picked ? m_sound.program : ideal.program;

    if (!notetracksynth::LiveSynth::Get().StartPreview(soundFont, bank, program, previewNotes, loop)) {
        LOGW() << "Couldn't preview the pattern " << pattern.path << " with " << soundFont;
        stopPatternPreview();
        return;
    }
    m_previewingPatternId = itemId;
    emit patternPreviewChanged();
}

bool MidiTrackItem::trackSoundIsPicked() const
{
    return m_sound.chosen || !m_sound.soundFont.empty() || m_currentSample >= 0;
}

std::string MidiTrackItem::previewSoundFont() const
{
    return midiLibrary() ? midiLibrary()->resolveSoundFont(trackSoundIsPicked() ? m_sound.soundFont : std::string()) : std::string();
}

void MidiTrackItem::preparePatternPreview()
{
    // Loading a big SoundFont takes a moment: start now, so the first play button plays at once
    notetracksynth::LiveSynth::Get().PreparePreview(previewSoundFont());
}

void MidiTrackItem::stopPatternPreview()
{
    if (m_previewingPatternId.isEmpty()) {
        return;
    }
    notetracksynth::LiveSynth::Get().StopPreview();
    m_previewingPatternId.clear();
    emit patternPreviewChanged();
}

namespace {
//! "Funk & Soul › Drums › 03 Tight groove": the name a pattern's loop box shows in its menu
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

void MidiTrackItem::insertPattern(const MidiPattern& pattern)
{
    if (!midiTrackNotes()) {
        return;
    }
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    const bool drums = isDrumPattern(pattern);
    // Patterns are written in C major / A minor. In a project with no key (and a track without its own),
    // name that key, so a key picked later moves this pattern along with everything added after it.
    if (!drums && project && !project->musicalKey().isSet() && trackMusicKey().tonic < 0) {
        project->setMusicalKey(au::trackedit::MusicalKey { 0, false });
    }
    const int transpose = drums ? 0 : patternTranspose();
    const double at = playback() && playback()->player() ? playback()->player()->playbackPosition().raw() : 0.0;

    // With no sound picked by the user, the track gets the sound the pattern's preview plays
    // (a drum kit for drums, a bass for bass, a piano or genre flavour for the rest). A sound the
    // user picked (an instrument, a SoundFont or a sampled instrument) is kept.
    const bool hasNotes = !midiTrackNotes()->notes(trackId()).empty();
    if (au::miditrack::takesPatternSound(m_sound, m_currentSample >= 0, hasNotes)) {
        const PatternPreviewSound suited = patternPreviewSound(pattern);
        MidiTrackSoundInfo sound;   // default SoundFont, not marked as picked
        sound.bank = suited.bank;
        sound.program = suited.program;
        midiTrackNotes()->setTrackSound(trackId(), sound);
    }

    const muse::Ret ret = midiTrackNotes()->insertMidiFile(trackId(), muse::io::path_t(pattern.path), at, transpose,
                                                                 patternLabel(pattern));
    if (!ret && interactive()) {
        interactive()->error(muse::trc("projectscene", "Couldn't add the pattern"), ret.text());
    }
}

au::miditrack::TrackMusic MidiTrackItem::trackMusicKey() const
{
    return midiTrackNotes() ? midiTrackNotes()->trackMusic(trackId()) : au::miditrack::TrackMusic {};
}

int MidiTrackItem::patternTranspose() const
{
    // Into the track's own key, else the project's (C major / A minor material, moved by relative major)
    const au::miditrack::TrackMusic own = trackMusicKey();
    if (own.tonic >= 0) {
        return au::miditrack::keyMoveSemitones(-1, false, own.tonic, own.minor);
    }
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    const au::trackedit::MusicalKey key = project ? project->musicalKey() : au::trackedit::MusicalKey {};
    return au::miditrack::keyMoveSemitones(-1, false, key.tonic, key.minor);
}

void MidiTrackItem::transposeTrack(int semitones)
{
    if (dispatcher()) {
        dispatcher()->dispatch(muse::rcommand::make_query(au::miditrack::MIDITRACK_TRANSPOSE_COMMAND, {
            { au::miditrack::MIDITRACK_TRACK_ID_PARAM, muse::Val(static_cast<int64_t>(trackId())) },
            { au::miditrack::MIDITRACK_SEMITONES_PARAM, muse::Val(semitones) },
        }));
    }
}

void MidiTrackItem::loadMidiFile()
{
    if (!midiTrackNotes() || !interactive()) {
        return;
    }
    const muse::io::path_t path = interactive()->selectOpeningFileSync(muse::trc("projectscene", "Load MIDI file"), muse::io::path_t(),
                                                                       //: File dialog filter
                                                                       { muse::trc("projectscene", "MIDI files") + " (*.mid *.midi)" });
    if (path.empty()) {
        return;
    }
    const muse::Ret ret = midiTrackNotes()->loadMidiFile(trackId(), path);
    if (!ret) {
        interactive()->error(muse::trc("projectscene", "Couldn't load the MIDI file"), ret.text());
    }
}

// ---- pitch view

bool MidiTrackItem::fitAllNotes() const
{
    return !midiTrackNotes() || midiTrackNotes()->pitchView(trackId()).fitAll;
}

void MidiTrackItem::setFitAllNotes(bool fit)
{
    if (!midiTrackNotes() || fit == fitAllNotes()) {
        return;
    }
    PitchView view = midiTrackNotes()->pitchView(trackId());
    if (fit) {
        view.fitAll = true;
    } else {
        // Zoom in on the middle of the notes; the keyboard then scrolls and zooms it
        view = zoomPitchView(view, 0.5, (view.low + view.high) / 2);
    }
    midiTrackNotes()->setPitchView(trackId(), view);
}

namespace {
const char* const TONIC_NAMES[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

QString keyName(int tonic, bool minor)
{
    return minor
           //: A musical key; %1 is the note name, e.g. "A minor"
           ? muse::qtrc("projectscene", "%1 minor").arg(TONIC_NAMES[tonic])
           //: A musical key; %1 is the note name, e.g. "C major"
           : muse::qtrc("projectscene", "%1 major").arg(TONIC_NAMES[tonic]);
}
}

QVariantList MidiTrackItem::trackKeys() const
{
    QVariantList result;
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    const au::trackedit::MusicalKey key = project ? project->musicalKey() : au::trackedit::MusicalKey {};
    result << entry(key.isSet()
                    //: Track key dropdown entry: the track uses the project's key; %1 is that key
                    ? muse::qtrc("projectscene", "Project key (%1)").arg(keyName(key.tonic, key.minor))
                    //: Track key dropdown entry: the track uses the project's key (the project has none)
                    : muse::qtrc("projectscene", "Project key"), 0);
    for (const bool minor : { false, true }) {
        for (int tonic = 0; tonic < 12; ++tonic) {
            result << entry(keyName(tonic, minor), result.size());
        }
    }
    return result;
}

int MidiTrackItem::trackKeyIndex() const
{
    if (!midiTrackNotes()) {
        return 0;
    }
    const TrackMusic music = midiTrackNotes()->trackMusic(trackId());
    return music.tonic < 0 ? 0 : 1 + music.tonic + (music.minor ? 12 : 0);
}

void MidiTrackItem::chooseTrackKey(int index)
{
    if (!midiTrackNotes() || index < 0 || index > 24) {
        return;
    }
    if (index == 0) {
        midiTrackNotes()->setTrackKey(trackId(), -1, false);
    } else {
        midiTrackNotes()->setTrackKey(trackId(), (index - 1) % 12, index > 12);
    }
}

double MidiTrackItem::trackTempo() const
{
    if (!midiTrackNotes()) {
        return 120.0;
    }
    const TrackMusic music = midiTrackNotes()->trackMusic(trackId());
    return music.tempo > 0.0 ? music.tempo : midiTrackNotes()->beatGrid().tempo;
}

void MidiTrackItem::setTrackTempo(double tempo)
{
    if (midiTrackNotes() && std::abs(tempo - trackTempo()) > 1e-6) {
        midiTrackNotes()->setTrackTempo(trackId(), tempo);
    }
}

bool MidiTrackItem::tempoLinked() const
{
    return !midiTrackNotes() || midiTrackNotes()->isTrackTempoLinked(trackId());
}

void MidiTrackItem::setTempoLinked(bool linked)
{
    if (midiTrackNotes()) {
        midiTrackNotes()->setTrackTempoLinked(trackId(), linked);
    }
}

bool MidiTrackItem::keyLocked() const
{
    return midiTrackNotes() && midiTrackNotes()->trackLocks(trackId()).key;
}

void MidiTrackItem::setKeyLocked(bool locked)
{
    if (midiTrackNotes()) {
        TrackLocks locks = midiTrackNotes()->trackLocks(trackId());
        locks.key = locked;
        midiTrackNotes()->setTrackLocks(trackId(), locks);
    }
}

bool MidiTrackItem::tempoLocked() const
{
    return midiTrackNotes() && midiTrackNotes()->trackLocks(trackId()).tempo;
}

void MidiTrackItem::setTempoLocked(bool locked)
{
    if (midiTrackNotes()) {
        TrackLocks locks = midiTrackNotes()->trackLocks(trackId());
        locks.tempo = locked;
        midiTrackNotes()->setTrackLocks(trackId(), locks);
    }
}

// ---- MIDI input

QVariantList MidiTrackItem::inputDevices() const
{
    QVariantList result;
    const auto devices = midiInputDevices() ? midiInputDevices()->devices() : std::vector<MidiInputDevice> {};
    const std::string current = midiInputDevices() ? midiInputDevices()->currentDevice().name : std::string();

    QString automatic = current.empty()
                        //: MIDI track input dropdown entry when no MIDI keyboard is connected
                        ? muse::qtrc("projectscene", "No MIDI device")
                        //: MIDI track input dropdown entry: use the connected MIDI device automatically; %1 is its name
                        : muse::qtrc("projectscene", "Automatic (%1)").arg(QString::fromStdString(current));
    result << entry(automatic, QString());

    for (const auto& device : devices) {
        const QString name = QString::fromStdString(device.name);
        result << entry(name, name);
    }
    return result;
}

int MidiTrackItem::inputDeviceIndex() const
{
    if (m_chosenDevice.empty() || !midiInputDevices()) {
        return 0;
    }
    const auto devices = midiInputDevices()->devices();
    for (size_t i = 0; i < devices.size(); ++i) {
        if (devices[i].name == m_chosenDevice) {
            return static_cast<int>(i) + 1;
        }
    }
    return 0;
}

void MidiTrackItem::setInputDeviceIndex(int index)
{
    if (!midiInputDevices()) {
        return;
    }
    const auto devices = midiInputDevices()->devices();
    m_chosenDevice = (index > 0 && index <= static_cast<int>(devices.size())) ? devices[index - 1].name : std::string();
    midiInputDevices()->setCurrentDevice(m_chosenDevice);
    emit inputDevicesChanged();
}

bool MidiTrackItem::isAudible() const
{
    return !muted();
}
