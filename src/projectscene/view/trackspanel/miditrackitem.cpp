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
#include <iterator>

#include <QFileInfo>
#include <QVariantMap>

#include "framework/global/translation.h"
#include "framework/global/log.h"

#include "musiclibrary/librarysearch.h"


using namespace au::projectscene;
using namespace au::miditrack;

namespace {
constexpr int DRUM_BANK = au::miditrack::DRUM_KIT_BANK;

// Menu item ids of the pattern and instrument pickers
const QString LOAD_MIDI_FILE_ID("load-midi-file");
const QString BROWSE_LIBRARY_ID("browse-library");
const QString PATTERN_ID_PREFIX("pattern:");
const QString LIBRARY_GENRE_PREFIX("library-genre:"); // "All N <genre> patterns…": the Library at that genre
// The header menu shows a short pick of each genre (all 4,000+ made it slow to open); the Library has the rest
constexpr size_t MENU_PATTERNS_PER_KIND = 4;
constexpr size_t MENU_FAVOURITES = 20;
constexpr size_t MENU_RECENT = 10;
const QString INSTRUMENT_ID_PREFIX("instrument:");
const QString SAMPLE_ID_PREFIX("sample:"); // daw/main: instruments made from audio
const QString EDIT_SAMPLE_ID("edit-sample");
const QString MANAGE_SAMPLES_ID("manage-samples");
const QString GET_SOUNDS_ID("get-sounds"); // daw/main: the Sound packs window (ADR-0022)
const char* SOUND_PACKS_URI = "audacity://projectscene/soundpacks";

QVariantMap entry(const QString& text, const QVariant& value)
{
    return QVariantMap { { "text", text }, { "value", value } };
}

QVariantMap menuItem(const QString& id, const QString& title)
{
    return QVariantMap { { "id", id }, { "title", title }, { "enabled", true } };
}

//! daw/main: the menu with each submenu replaced by one placeholder item and `lazySubmenu` = its id;
//! the submenus go to `store`. Converting a menu to QML copies all of it for every row that reads it,
//! so a menu that carried all its submenus (thousands of items) opened slowly.
QVariantList withLazySubmenus(const QVariantList& menu, QHash<QString, QVariantList>& store)
{
    store.clear();
    QVariantList result;
    result.reserve(menu.size());
    for (const QVariant& v : menu) {
        QVariantMap item = v.toMap();
        const QVariantList subitems = item.value("subitems").toList();
        if (!subitems.isEmpty()) {
            const QString id = item.value("id").toString();
            store.insert(id, subitems);
            item["lazySubmenu"] = id;
            item["subitems"] = QVariantList { QVariantMap { { "id", id + "/…" }, { "title", QStringLiteral("…") } } };
        }
        result << item;
    }
    return result;
}

//! A menu item whose submenu is fetched with subMenu(id) when it opens
QVariantMap lazySubmenuItem(const QString& id, const QString& title)
{
    QVariantMap item = menuItem(id, title);
    item["lazySubmenu"] = id;
    item["subitems"] = QVariantList { QVariantMap { { "id", id + "/…" }, { "title", QStringLiteral("…") } } };
    return item;
}

const QString FAVOURITE_SOUND_ID_PREFIX("favsound:"); // daw/main: a starred preset of another SoundFont
const QString SOUNDFONT_ID_PREFIX("soundfont:"); // daw/main: the sound menu
const QString LOAD_SOUNDFONT_ID("load-soundfont");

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
    //: Kind of a preset MIDI pattern (singular): held chords, shown before its name in the pattern picker
    if (lower == "pads") { return muse::qtrc("projectscene", "Pad"); }
    //: Kind of a preset MIDI pattern (singular): long held low notes, shown before its name in the pattern picker
    if (lower == "drones") { return muse::qtrc("projectscene", "Drone"); }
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
    // daw/main: the instrument and sound menus are cached; a new sound (or SoundFont list) builds them again
    connect(this, &MidiTrackItem::soundChanged, this, [this]() {
        m_instrumentMenuValid = false;
        emit soundMenusChanged();
    });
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
                emit inputDevicesChanged(); // daw/main: the voice input is a track input (ADR-0030)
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
        setPatterns(midiLibrary()->patterns());
    }
    if (favourites()) {
        favourites()->changed().onNotify(this, [this]() { onFavouritesChanged(); },
                                         muse::async::Asyncable::Mode::SetReplace);
    }
    if (patternActions()) {
        patternActions()->previewChanged().onNotify(this, [this]() { onPatternPreviewChanged(); },
                                                     muse::async::Asyncable::Mode::SetReplace);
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
    //: Entry of a MIDI track's sound dropdown: add a .sf2/.sf3 file to the library
    result << entry(muse::qtrc("projectscene", "Load sound file…"), QString("load"));
    //: Last entry of a MIDI track's sound dropdown: opens the Sound packs window (optional downloads)
    result << entry(muse::qtrc("projectscene", "Get more sounds…"), QString("get-sounds"));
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
    if (index == loadIndex + 1) {
        openSoundPacks();
        emit soundChanged();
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
    if (!m_instrumentMenuValid) {
        buildInstrumentMenu();
    }
    return m_instrumentMenu;
}

std::string MidiTrackItem::instrumentFavouriteKey(size_t index) const
{
    const SoundFontInstrument& in = m_instruments[index];
    return soundFavouriteKey(QFileInfo(QString::fromStdString(m_instrumentsPath)).fileName().toStdString(), in.bank, in.program, in.name);
}

void MidiTrackItem::buildInstrumentMenu() const
{
    QVariantList result;
    auto isFavourite = [this](size_t i) { return favourites() && favourites()->isFavourite(instrumentFavouriteKey(i)); };

    // daw/main: starred presets of every installed SoundFont, first (other SoundFonts' ones switch the track to it)
    m_favouriteSounds.clear();
    QVariantList favouriteItems;
    if (favourites() && midiLibrary()) {
        const std::string currentFile = toLower(QFileInfo(QString::fromStdString(m_instrumentsPath)).fileName().toStdString());
        const auto library = midiLibrary()->soundFonts();
        for (const std::string& key : favourites()->favourites()) {
            const auto fav = parseSoundFavouriteKey(key);
            if (!fav) {
                continue;
            }
            QVariantMap item;
            if (fav->soundFontFileName == currentFile) {
                const auto it = std::find_if(m_instruments.begin(), m_instruments.end(), [&](const SoundFontInstrument& in) {
                    return in.bank == fav->bank && in.program == fav->program;
                });
                if (it == m_instruments.end()) {
                    continue;
                }
                const auto i = static_cast<size_t>(it - m_instruments.begin());
                item = menuItem(INSTRUMENT_ID_PREFIX + QString::number(i), QString::fromStdString(it->name));
                item["selectable"] = true;
                item["selected"] = m_currentSample < 0 && static_cast<int>(i) == instrumentIndex();
            } else {
                const auto file = std::find_if(library.begin(), library.end(), [&](const SoundFontFile& f) {
                    return toLower(QFileInfo(QString::fromStdString(f.path)).fileName().toStdString()) == fav->soundFontFileName;
                });
                if (file == library.end()) {
                    continue; // that SoundFont isn't installed (any more)
                }
                m_favouriteSounds.push_back({ file->name, file->path, fav->bank, fav->program, key });
                //: A starred instrument of another SoundFont in the instrument picker; %1 = instrument, %2 = SoundFont
                item = menuItem(FAVOURITE_SOUND_ID_PREFIX + QString::number(m_favouriteSounds.size() - 1),
                                muse::qtrc("projectscene", "%1 (%2)").arg(QString::fromStdString(fav->name), baseName(file->name)));
            }
            item["preview"] = true;
            item["favourite"] = true;
            favouriteItems << item;
        }
    }
    if (!favouriteItems.isEmpty()) {
        //: Instrument picker submenu: starred instruments (of any SoundFont)
        QVariantMap favs = menuItem("favourite-sounds", muse::qtrc("projectscene", "Favourites"));
        favs["subitems"] = favouriteItems;
        result << favs;
        result << QVariantMap(); // separator
    }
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
            item["preview"] = true;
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
            // Starred instruments lead their family
            std::vector<size_t> ordered;
            std::copy_if(group->instruments.begin(), group->instruments.end(), std::back_inserter(ordered), isFavourite);
            std::copy_if(group->instruments.begin(), group->instruments.end(), std::back_inserter(ordered),
                         [&](size_t i) { return !isFavourite(i); });
            for (const size_t i : ordered) {
                QVariantMap item = menuItem(INSTRUMENT_ID_PREFIX + QString::number(i), QString::fromStdString(m_instruments[i].name));
                item["selectable"] = true;
                item["selected"] = static_cast<int>(i) == current;
                item["preview"] = true;
                item["favourite"] = isFavourite(i);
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
    //: Instrument picker: opens the Sound packs window (optional SoundFont downloads)
    result << menuItem(GET_SOUNDS_ID, muse::qtrc("projectscene", "Get more sounds…"));
    m_instrumentMenu = withLazySubmenus(result, m_instrumentSubMenus);
    m_instrumentMenuValid = true;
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
    if (itemId == GET_SOUNDS_ID) {
        openSoundPacks();
        return;
    }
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
    // daw/main: a starred preset of another SoundFont: that SoundFont and preset
    const int fav = menuItemIndex(itemId, FAVOURITE_SOUND_ID_PREFIX);
    if (fav >= 0) {
        if (midiTrackNotes() && fav < static_cast<int>(m_favouriteSounds.size())) {
            const FavouriteSound& f = m_favouriteSounds[static_cast<size_t>(fav)];
            MidiTrackSoundInfo sound = m_sound;
            sound.soundFont = f.soundFontName;
            sound.bank = f.bank;
            sound.program = f.program;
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

void MidiTrackItem::setPatterns(std::vector<MidiPattern> patterns)
{
    m_patterns = std::move(patterns);
    m_patternByKey.clear();
    m_patternKeys.clear();
    m_patternKeys.reserve(m_patterns.size());
    for (size_t i = 0; i < m_patterns.size(); ++i) {
        const MidiPattern& p = m_patterns[i];
        m_patternKeys.push_back(musiclibrary::libraryKey(p.category, p.kind,
                                                         QFileInfo(QString::fromStdString(p.path)).fileName().toStdString()));
        m_patternByKey.emplace(m_patternKeys.back(), i);
    }
    m_patternGroups = groupPatterns(m_patterns);
    m_patternGroupOf.assign(m_patterns.size(), 0);
    for (size_t g = 0; g < m_patternGroups.size(); ++g) {
        for (const size_t i : m_patternGroups[g].patterns) {
            m_patternGroupOf[i] = g;
        }
    }
    m_patternMenuValid = false;
}

QVariantMap MidiTrackItem::patternItem(size_t index) const
{
    const MidiPattern& pattern = m_patterns[index];
    const QString name = QString::fromStdString(pattern.name);
    QVariantMap item = menuItem(PATTERN_ID_PREFIX + QString::number(index), pattern.kind.empty()
                                ? name
                                //: Pattern picker entry; %1 is the kind (Drums, Bass, Chords, Melody, Arpeggio), %2 the pattern name
                                : muse::qtrc("projectscene", "%1: %2").arg(patternKindName(pattern.kind), name));
    item["preview"] = true; // a play button on the item's right (PreviewMenu)
    item["favourite"] = isPatternFavourite(index); // and a star left of it
    return item;
}

QVariantList MidiTrackItem::patternItems(const std::vector<std::string>& keys, size_t limit) const
{
    QVariantList items;
    for (const std::string& key : keys) {
        if (static_cast<size_t>(items.size()) >= limit) {
            break;
        }
        const auto it = m_patternByKey.find(key);
        if (it == m_patternByKey.end()) {
            continue;
        }
        QVariantMap item = patternItem(it->second);
        //: Pattern picker entry in Favourites/Recent; %1 is the entry ("Bass: Night drive"), %2 the genre
        item["title"] = muse::qtrc("projectscene", "%1 (%2)").arg(item["title"].toString(),
                                                                  QString::fromStdString(m_patterns[it->second].category));
        items << item;
    }
    return items;
}

bool MidiTrackItem::isPatternFavourite(size_t index) const
{
    return index < m_patternKeys.size() && m_favouritePatternKeys.count(m_patternKeys[index]) > 0;
}

QVariantList MidiTrackItem::patternMenu() const
{
    if (!m_patternMenuValid) {
        rebuildPatternMenu();
    }
    return m_patternMenu;
}

QVariantList MidiTrackItem::genreSubMenu(size_t g) const
{
    const PatternGroup& group = m_patternGroups[g];
    QVariantList subitems;
    std::string previousKind;
    const auto picks = pickMenuPatternsWithFavourites(m_patterns, group.patterns, MENU_PATTERNS_PER_KIND,
                                                      [this](size_t i) { return isPatternFavourite(i); });
    for (const size_t i : picks) {
        const MidiPattern& pattern = m_patterns[i];
        if (!subitems.isEmpty() && toLower(pattern.kind) != toLower(previousKind)) {
            subitems << QVariantMap(); // separator between kinds
        }
        previousKind = pattern.kind;
        subitems << patternItem(i);
    }
    const QString genreName = QString::fromStdString(group.category);
    subitems << QVariantMap();
    //: Last entry of a genre in the pattern picker: opens the Library panel at that genre; %1 = count, %2 = genre
    subitems << menuItem(LIBRARY_GENRE_PREFIX + genreName, muse::qtrc("projectscene", "All %1 %2 patterns…")
                         .arg(group.patterns.size()).arg(genreName));
    return subitems;
}

void MidiTrackItem::rebuildPatternMenu() const
{
    m_favouritePatternKeys.clear();
    if (favourites()) {
        for (const std::string& key : favourites()->favourites()) {
            if (m_patternByKey.count(key)) {
                m_favouritePatternKeys.insert(key);
            }
        }
    }
    m_patternSubMenus.clear();
    for (size_t g = 0; g < m_patternGroups.size(); ++g) {
        m_patternSubMenus.insert("genre:" + QString::fromStdString(m_patternGroups[g].category), genreSubMenu(g));
    }
    rebuildPatternRootMenu();
    m_patternMenuValid = true;
}

void MidiTrackItem::rebuildPatternRootMenu() const
{
    QVariantList result;
    //: Pattern picker entry: opens the Library panel to search all patterns
    result << menuItem(BROWSE_LIBRARY_ID, muse::qtrc("projectscene", "Browse library…"));
    //: Pattern picker entry: replace the track's notes with a .mid file
    result << menuItem(LOAD_MIDI_FILE_ID, muse::qtrc("projectscene", "Load MIDI file…"));

    m_patternSubMenus.remove("favourites");
    m_patternSubMenus.remove("recent");
    if (favourites()) {
        const QVariantList favs = patternItems(favourites()->favourites(), MENU_FAVOURITES);
        const QVariantList recent = patternItems(favourites()->recent(), MENU_RECENT);
        if (!favs.isEmpty() || !recent.isEmpty()) {
            result << QVariantMap(); // separator
        }
        if (!favs.isEmpty()) {
            m_patternSubMenus.insert("favourites", favs);
            //: Pattern picker submenu: starred patterns
            result << lazySubmenuItem("favourites", muse::qtrc("projectscene", "Favourites"));
        }
        if (!recent.isEmpty()) {
            m_patternSubMenus.insert("recent", recent);
            //: Pattern picker submenu: patterns added most recently
            result << lazySubmenuItem("recent", muse::qtrc("projectscene", "Recently added"));
        }
    }

    if (!m_patternGroups.empty()) {
        result << QVariantMap(); // separator
    }
    for (const PatternGroup& group : m_patternGroups) {
        const QString genreName = QString::fromStdString(group.category);
        result << lazySubmenuItem("genre:" + genreName, genreName);
    }
    m_patternMenu = result;
}

void MidiTrackItem::onFavouritesChanged()
{
    if (m_patternMenuValid && favourites()) {
        std::set<std::string> now;
        for (const std::string& key : favourites()->favourites()) {
            if (m_patternByKey.count(key)) {
                now.insert(key);
            }
        }
        // Only the genres whose starred patterns changed are built again
        std::set<size_t> touched;
        for (const auto* from : { &now, &m_favouritePatternKeys }) {
            const auto* other = from == &now ? &m_favouritePatternKeys : &now;
            for (const std::string& key : *from) {
                if (!other->count(key)) {
                    touched.insert(m_patternGroupOf[m_patternByKey.at(key)]);
                }
            }
        }
        m_favouritePatternKeys = std::move(now);
        for (const size_t g : touched) {
            m_patternSubMenus.insert("genre:" + QString::fromStdString(m_patternGroups[g].category), genreSubMenu(g));
        }
        const QVariantList before = m_patternMenu;
        rebuildPatternRootMenu(); // small; Favourites and Recently added are rebuilt with it
        if (before != m_patternMenu) {
            emit patternsChanged();
        }
    }
    m_instrumentMenuValid = false;
    emit soundMenusChanged();
}

void MidiTrackItem::handlePatternMenuItem(const QString& itemId)
{
    if (itemId == BROWSE_LIBRARY_ID) {
        stopPatternPreview();
        browseLibrary();
        return;
    }
    if (itemId == LOAD_MIDI_FILE_ID) {
        loadMidiFile();
        return;
    }
    if (itemId.startsWith(LIBRARY_GENRE_PREFIX)) {
        stopPatternPreview();
        browseLibrary(itemId.mid(LIBRARY_GENRE_PREFIX.size()).toStdString());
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
    if (itemId == m_previewingPatternId || index < 0 || index >= static_cast<int>(m_patterns.size()) || !patternActions()) {
        stopPatternPreview();
        return;
    }
    // The pattern as "Add" would put it on this track: at the project tempo, in the track's key
    if (!patternActions()->startPreview(trackId(), m_patterns[static_cast<size_t>(index)])) {
        stopPatternPreview();
        return;
    }
    m_previewingPatternId = itemId;
    emit patternPreviewChanged();
}

void MidiTrackItem::preparePatternPreview()
{
    if (patternActions()) {
        patternActions()->preparePreview(trackId());
    }
}

void MidiTrackItem::stopPatternPreview()
{
    if (m_previewingPatternId.isEmpty()) {
        return;   // a preview started elsewhere (the Library panel) keeps playing
    }
    m_previewingPatternId.clear();
    if (patternActions()) {
        patternActions()->stopPreview();
    }
    emit patternPreviewChanged();
}

void MidiTrackItem::onPatternPreviewChanged()
{
    // daw/main: a sound preview of ours was replaced by another preview, or it stopped
    if (!m_previewingSoundId.isEmpty() && (!patternActions() || patternActions()->previewingPattern() != m_previewingSoundKey)) {
        m_previewingSoundId.clear();
        m_previewingSoundKey.clear();
        emit soundPreviewChanged();
    }

    // Another preview (another track's menu, the Library panel) took over, or it stopped
    if (m_previewingPatternId.isEmpty() || !patternActions()) {
        return;
    }
    const int index = menuItemIndex(m_previewingPatternId, PATTERN_ID_PREFIX);
    const bool ours = index >= 0 && index < static_cast<int>(m_patterns.size())
                      && patternActions()->previewingPattern() == m_patterns[static_cast<size_t>(index)].path;
    if (!ours) {
        m_previewingPatternId.clear();
        emit patternPreviewChanged();
    }
}

// ---- daw/main: submenus on demand, the sound menu and sound previews

QVariantList MidiTrackItem::subMenu(const QString& itemId) const
{
    if (m_patternMenuValid && m_patternSubMenus.contains(itemId)) {
        return m_patternSubMenus.value(itemId);
    }
    if (!m_instrumentMenuValid) {
        buildInstrumentMenu();
    }
    return m_instrumentSubMenus.value(itemId);
}

QVariantList MidiTrackItem::soundFontMenu() const
{
    QVariantList result;
    const QVariantList entries = soundFonts();
    const int current = soundFontIndex();
    const auto library = midiLibrary() ? midiLibrary()->soundFonts() : std::vector<SoundFontFile> {};
    auto key = [&](int i) {
        return i >= 1 && i <= static_cast<int>(library.size())
               ? soundFontFavouriteKey(QFileInfo(QString::fromStdString(library[static_cast<size_t>(i - 1)].path)).fileName().toStdString())
               : std::string();
    };
    auto isFavourite = [&](int i) {
        const std::string k = key(i);
        return !k.empty() && favourites() && favourites()->isFavourite(k);
    };
    // The last two entries of soundFonts() are "Load sound file…" and "Get more sounds…"
    const int count = static_cast<int>(entries.size()) - 2;
    std::vector<int> order;
    if (count > 0) {
        order.push_back(0); // the default stays first, then the starred SoundFonts
    }
    for (int i = 1; i < count; ++i) {
        if (isFavourite(i)) {
            order.push_back(i);
        }
    }
    for (int i = 1; i < count; ++i) {
        if (!isFavourite(i)) {
            order.push_back(i);
        }
    }
    for (const int i : order) {
        QVariantMap item = menuItem(SOUNDFONT_ID_PREFIX + QString::number(i), entries[i].toMap().value("text").toString());
        item["selectable"] = true;
        item["selected"] = i == current;
        const bool installed = !(i == 0 && midiLibrary() && midiLibrary()->defaultSoundFont().empty());
        item["preview"] = installed;
        item["enabled"] = installed || i != 0;
        if (!key(i).empty()) {
            item["favourite"] = isFavourite(i);
        }
        result << item;
    }
    result << QVariantMap(); // separator
    //: Entry of a MIDI track's sound menu: add a .sf2/.sf3 file to the library
    result << menuItem(LOAD_SOUNDFONT_ID, muse::qtrc("projectscene", "Load sound file…"));
    //: Entry of a MIDI track's sound menu: opens the Sound packs window (optional downloads)
    result << menuItem(GET_SOUNDS_ID, muse::qtrc("projectscene", "Get more sounds…"));
    return result;
}

QString MidiTrackItem::soundFontName() const
{
    const QVariantList entries = soundFonts();
    const int current = soundFontIndex();
    return current >= 0 && current < entries.size() ? entries[current].toMap().value("text").toString() : QString();
}

void MidiTrackItem::handleSoundFontMenuItem(const QString& itemId)
{
    stopSoundPreview();
    if (itemId == LOAD_SOUNDFONT_ID) {
        loadSoundFontFile();
        return;
    }
    if (itemId == GET_SOUNDS_ID) {
        openSoundPacks();
        return;
    }
    const int index = menuItemIndex(itemId, SOUNDFONT_ID_PREFIX);
    if (index >= 0) {
        chooseSoundFont(index);
    }
}

QString MidiTrackItem::previewingSoundId() const
{
    return m_previewingSoundId;
}

void MidiTrackItem::toggleSoundPreview(const QString& itemId)
{
    if (itemId == m_previewingSoundId || !patternActions() || !midiLibrary()) {
        stopSoundPreview();
        return;
    }
    std::string path;
    int bank = 0;
    int program = 0;
    if (const int i = menuItemIndex(itemId, INSTRUMENT_ID_PREFIX); i >= 0 && i < static_cast<int>(m_instruments.size())) {
        path = m_instrumentsPath;
        bank = m_instruments[static_cast<size_t>(i)].bank;
        program = m_instruments[static_cast<size_t>(i)].program;
    } else if (const int fv = menuItemIndex(itemId, FAVOURITE_SOUND_ID_PREFIX); fv >= 0 && fv < static_cast<int>(m_favouriteSounds.size())) {
        const FavouriteSound& f = m_favouriteSounds[static_cast<size_t>(fv)];
        path = f.path;
        bank = f.bank;
        program = f.program;
    } else if (const int k = menuItemIndex(itemId, SAMPLE_ID_PREFIX); k >= 0 && k < static_cast<int>(m_samples.size())) {
        path = m_samples[static_cast<size_t>(k)].path;
    } else if (const int f = menuItemIndex(itemId, SOUNDFONT_ID_PREFIX); f >= 0) {
        // A SoundFont with the track's instrument (its first preset if it lacks that one)
        const auto library = midiLibrary()->soundFonts();
        if (f == 0) {
            path = midiLibrary()->defaultSoundFont();
        } else if (f <= static_cast<int>(library.size())) {
            path = library[static_cast<size_t>(f - 1)].path;
        } else {
            path = midiLibrary()->resolveSoundFont(m_sound.soundFont);
        }
        if (m_currentSample < 0) {
            bank = m_sound.bank;
            program = m_sound.program;
        }
    }
    if (path.empty() || !patternActions()->startSoundPreview(path, bank, program)) {
        stopSoundPreview();
        return;
    }
    m_previewingSoundKey = miditrack::soundPreviewKey(path, bank, program);
    m_previewingSoundId = itemId;
    emit soundPreviewChanged();
}

void MidiTrackItem::stopSoundPreview()
{
    if (m_previewingSoundId.isEmpty()) {
        return;
    }
    m_previewingSoundId.clear();
    m_previewingSoundKey.clear();
    if (patternActions() && patternActions()->previewingPattern().rfind("sound|", 0) == 0) {
        patternActions()->stopPreview();
    }
    emit soundPreviewChanged();
}

void MidiTrackItem::toggleFavourite(const QString& itemId)
{
    if (!favourites()) {
        return;
    }
    std::string key;
    if (const int i = menuItemIndex(itemId, PATTERN_ID_PREFIX); i >= 0 && i < static_cast<int>(m_patternKeys.size())) {
        key = m_patternKeys[static_cast<size_t>(i)];
    } else if (const int n = menuItemIndex(itemId, INSTRUMENT_ID_PREFIX); n >= 0 && n < static_cast<int>(m_instruments.size())) {
        key = instrumentFavouriteKey(static_cast<size_t>(n));
    } else if (const int f = menuItemIndex(itemId, FAVOURITE_SOUND_ID_PREFIX); f >= 0 && f < static_cast<int>(m_favouriteSounds.size())) {
        key = m_favouriteSounds[static_cast<size_t>(f)].key;
    } else if (const int k = menuItemIndex(itemId, SOUNDFONT_ID_PREFIX); k >= 1 && midiLibrary()) {
        const auto library = midiLibrary()->soundFonts();
        if (k <= static_cast<int>(library.size())) {
            key = soundFontFavouriteKey(QFileInfo(QString::fromStdString(library[static_cast<size_t>(k - 1)].path)).fileName().toStdString());
        }
    }
    if (!key.empty()) {
        favourites()->setFavourite(key, !favourites()->isFavourite(key));
    }
}

void MidiTrackItem::prepareSoundPreview()
{
    if (patternActions() && midiLibrary()) {
        patternActions()->prepareSoundPreview(m_instrumentsPath);
    }
}

void MidiTrackItem::insertPattern(const MidiPattern& pattern)
{
    if (!patternActions()) {
        return;
    }
    const double at = playback() && playback()->player() ? playback()->player()->playbackPosition().raw() : 0.0;
    const muse::Ret ret = patternActions()->insertPattern(trackId(), pattern, at);
    if (!ret && interactive()) {
        interactive()->error(muse::trc("projectscene", "Couldn't add the pattern"), ret.text());
    }
}

void MidiTrackItem::browseLibrary(const std::string& genre)
{
    // The Library panel adds to the highlighted MIDI track: make it this one
    if (selectionController()) {
        const auto selected = selectionController()->selectedTracks();
        if (selected.size() != 1 || selected.front() != trackId()) {
            selectionController()->setSelectedTracks({ trackId() });
        }
    }
    if (trackNavigationController() && trackNavigationController()->focusedTrack() != trackId()) {
        trackNavigationController()->setFocus(trackedit::TrackFocus::track(trackId()));
    }
    if (!genre.empty() && patternActions()) {
        patternActions()->requestLibraryGenre(genre); // taken now by an open panel, else when it is made
    }
    if (dispatcher()) {
        static const muse::rcommand::Command DOCK_SET_OPEN("command://dock/set-open");
        dispatcher()->dispatch(muse::rcommand::make_query(DOCK_SET_OPEN, {
            { "dock_name", muse::Val(std::string("libraryPanel")) },
            { "open", muse::Val(true) },
        }));
    }
}

void MidiTrackItem::openSoundPacks()
{
    if (interactive()) {
        interactive()->open(muse::UriQuery(muse::Uri(SOUND_PACKS_URI)));
    }
}

void MidiTrackItem::transposeTrack(int semitones)
{
    // On a voice track the octave buttons also move what the voice plays, so sung notes stay with
    // the track's notes (the voice octave is clamped to its -2..+2)
    if (voiceInput() && voiceMidi() && semitones % 12 == 0 && semitones != 0) {
        voiceMidi()->setOctaveShift(voiceMidi()->octaveShift() + semitones / 12);
    }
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
    // daw/main: hum or sing and this track plays it (ADR-0030); always the last entry
    //: MIDI track input dropdown entry: the track plays what is hummed or sung into the microphone
    result << entry(muse::qtrc("projectscene", "Voice (microphone)"), QStringLiteral("voice"));
    return result;
}

bool MidiTrackItem::voiceInput() const
{
    return trackInputs() && trackInputs()->trackInput(trackId()).kind == record::TrackInputKind::Microphone;
}

int MidiTrackItem::inputDeviceIndex() const
{
    if (voiceInput()) {
        return static_cast<int>(midiInputDevices() ? midiInputDevices()->devices().size() : 0) + 1;
    }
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
    // daw/main: the entry after the MIDI devices is the voice (ADR-0030), stored as a microphone input
    const bool voice = index == static_cast<int>(devices.size()) + 1;
    if (trackInputs() && voice != voiceInput()) {
        trackInputs()->setTrackInput(trackId(), voice ? record::TrackInput { record::TrackInputKind::Microphone, std::string() }
                                     : record::TrackInput {});
    }
    if (voice) {
        emit inputDevicesChanged();
        return;
    }
    m_chosenDevice = (index > 0 && index <= static_cast<int>(devices.size())) ? devices[index - 1].name : std::string();
    midiInputDevices()->setCurrentDevice(m_chosenDevice);
    emit inputDevicesChanged();
}

bool MidiTrackItem::isAudible() const
{
    return !muted();
}
