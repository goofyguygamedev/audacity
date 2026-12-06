/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "miditrackitem.h"

#include <cmath>

#include <QFileInfo>
#include <QVariantMap>

#include "framework/global/translation.h"

using namespace au::projectscene;
using namespace au::miditrack;

namespace {
constexpr int DRUM_BANK = au::miditrack::DRUM_KIT_BANK;

// Menu item ids of the pattern and instrument pickers
const QString LOAD_MIDI_FILE_ID("load-midi-file");
const QString PATTERN_ID_PREFIX("pattern:");
const QString INSTRUMENT_ID_PREFIX("instrument:");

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

QString instrumentFamilyName(au::miditrack::InstrumentFamily family)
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

//! Semitones to move a C major / A minor pattern into the project key (smallest move)
int transposeForKey(const au::trackedit::MusicalKey& key)
{
    if (!key.isSet()) {
        return 0;
    }
    int shift = (key.minor ? key.tonic + 3 : key.tonic) % 12; // minor keys use their relative major
    if (shift > 6) {
        shift -= 12;
    }
    return shift;
}
}

MidiTrackItem::MidiTrackItem(QObject* parent)
    : TrackItem(parent)
{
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
            project->musicalKeyChanged().onReceive(this, [this](const trackedit::MusicalKey&) { emit locksChanged(); },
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
    const std::string path = midiLibrary()->resolveSoundFont(m_sound.soundFont);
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
    midiTrackNotes()->setTrackSound(trackId(), sound);
}

QVariantList MidiTrackItem::instrumentMenu() const
{
    QVariantList result;
    const int current = instrumentIndex();
    for (const InstrumentGroup& group : groupInstruments(m_instruments)) {
        QVariantList subitems;
        bool containsCurrent = false;
        for (const size_t i : group.instruments) {
            QVariantMap item = menuItem(INSTRUMENT_ID_PREFIX + QString::number(i), QString::fromStdString(m_instruments[i].name));
            item["selectable"] = true;
            item["selected"] = static_cast<int>(i) == current;
            containsCurrent = containsCurrent || static_cast<int>(i) == current;
            subitems << item;
        }
        QVariantMap family = menuItem("family:" + QString::number(static_cast<int>(group.family)), instrumentFamilyName(group.family));
        family["selectable"] = true;
        family["selected"] = containsCurrent;
        family["subitems"] = subitems;
        result << family;
    }
    if (result.isEmpty()) {
        //: Instrument picker when the SoundFont couldn't be read
        QVariantMap none = menuItem("none", muse::qtrc("projectscene", "No instruments"));
        none["enabled"] = false;
        result << none;
    }
    return result;
}

QString MidiTrackItem::instrumentName() const
{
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
    chooseInstrument(menuItemIndex(itemId, INSTRUMENT_ID_PREFIX));
}

void MidiTrackItem::chooseInstrument(int index)
{
    if (!midiTrackNotes() || index < 0 || index >= static_cast<int>(m_instruments.size())) {
        return;
    }
    MidiTrackSoundInfo sound = m_sound;
    sound.bank = m_instruments[index].bank;
    sound.program = m_instruments[index].program;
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
            subitems << menuItem(PATTERN_ID_PREFIX + QString::number(i), pattern.kind.empty()
                                 ? name
                                 //: Pattern picker entry; %1 is the kind (Drums, Bass, Chords, Melody, Arpeggio), %2 the pattern name
                                 : muse::qtrc("projectscene", "%1: %2").arg(patternKindName(pattern.kind), name));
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
        insertPattern(m_patterns[index]);
    }
}

void MidiTrackItem::insertPattern(const MidiPattern& pattern)
{
    if (!midiTrackNotes()) {
        return;
    }
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    const bool drums = isDrumPattern(pattern);
    const int transpose = (project && !drums) ? transposeForKey(project->musicalKey()) : 0;
    const double at = playback() && playback()->player() ? playback()->player()->playbackPosition().raw() : 0.0;

    // Drum patterns need a drum kit
    if (drums && m_sound.bank != DRUM_BANK) {
        MidiTrackSoundInfo sound = m_sound;
        sound.bank = DRUM_BANK;
        sound.program = 0;
        midiTrackNotes()->setTrackSound(trackId(), sound);
    }

    const muse::Ret ret = midiTrackNotes()->insertMidiFile(trackId(), muse::io::path_t(pattern.path), at, transpose);
    if (!ret && interactive()) {
        interactive()->error(muse::trc("projectscene", "Couldn't add the pattern"), ret.text());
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
    const trackedit::MusicalKey key = project ? project->musicalKey() : trackedit::MusicalKey {};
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
