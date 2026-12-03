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
constexpr int DRUM_BANK = 128;
constexpr int PATTERN_TITLE_ENTRY = 0;
constexpr int PATTERN_LOAD_FILE_ENTRY = 1;
constexpr int PATTERN_FIRST_ENTRY = 2;

QVariantMap entry(const QString& text, const QVariant& value)
{
    return QVariantMap { { "text", text }, { "value", value } };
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

QVariantList MidiTrackItem::instruments() const
{
    QVariantList result;
    for (size_t i = 0; i < m_instruments.size(); ++i) {
        const auto& inst = m_instruments[i];
        const QString name = QString::fromStdString(inst.name);
        result << entry(inst.bank == DRUM_BANK
                        //: Instrument dropdown entry for a drum kit; %1 is the kit's name
                        ? muse::qtrc("projectscene", "Drums: %1").arg(name)
                        : name,
                        static_cast<int>(i));
    }
    if (result.isEmpty()) {
        //: Instrument dropdown when the SoundFont couldn't be read
        result << entry(muse::qtrc("projectscene", "No instruments"), -1);
    }
    return result;
}

int MidiTrackItem::instrumentIndex() const
{
    for (size_t i = 0; i < m_instruments.size(); ++i) {
        if (m_instruments[i].bank == m_sound.bank && m_instruments[i].program == m_sound.program) {
            return static_cast<int>(i);
        }
    }
    return 0;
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

QVariantList MidiTrackItem::patterns() const
{
    QVariantList result;
    //: Title entry of a MIDI track's pattern dropdown
    result << entry(muse::qtrc("projectscene", "Add pattern…"), -1);
    //: Pattern dropdown entry: replace the track's notes with a .mid file
    result << entry(muse::qtrc("projectscene", "Load MIDI file…"), -2);
    for (size_t i = 0; i < m_patterns.size(); ++i) {
        //: Pattern dropdown entry; %1 is the category (Drums, Bass…), %2 the pattern name
        result << entry(muse::qtrc("projectscene", "%1: %2")
                        .arg(QString::fromStdString(m_patterns[i].category), QString::fromStdString(m_patterns[i].name)),
                        static_cast<int>(i));
    }
    return result;
}

void MidiTrackItem::choosePattern(int index)
{
    if (index == PATTERN_LOAD_FILE_ENTRY) {
        loadMidiFile();
    } else if (index >= PATTERN_FIRST_ENTRY && index - PATTERN_FIRST_ENTRY < static_cast<int>(m_patterns.size())) {
        insertPattern(m_patterns[index - PATTERN_FIRST_ENTRY]);
    }
    (void)PATTERN_TITLE_ENTRY;
    emit patternsChanged(); // the dropdown goes back to its title
}

void MidiTrackItem::insertPattern(const MidiPattern& pattern)
{
    if (!midiTrackNotes()) {
        return;
    }
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    const bool drums = toLower(pattern.category) == "drums";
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
