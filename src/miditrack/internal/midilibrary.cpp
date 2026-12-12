/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "midilibrary.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTimer>

#include "framework/global/log.h"
#include "framework/global/settings.h"
#include "framework/global/translation.h"

#include "au3-note-track/NoteTrackSynth.h"

using namespace au::miditrack;

namespace {
const muse::Settings::Key DEFAULT_SOUNDFONT("miditrack", "miditrack/defaultSoundFont");

//! Projects store a sampled instrument relative to the user's library, so they survive a move
//! of the user data folder (and work on another machine that has the same instrument)
const std::string SAMPLED_PREFIX("Sampled Instruments/");

//! Remembers renamed and moved instruments, so projects that use an old place still find them
const QString MOVES_FILE(".moved.json");
const QString SOURCE_WAV_SUFFIX(".sample.wav");
const QString SOURCE_JSON_SUFFIX(".sample.json");

QString q(const muse::io::path_t& p)
{
    return p.toQString();
}

//! "<dir>/<base>" of an instrument's .sf2, to which the source files' suffixes are added
QString stemOf(const QString& sf2Path)
{
    const QFileInfo fi(sf2Path);
    return fi.absolutePath() + "/" + fi.completeBaseName();
}

bool writeFile(const QString& path, const char* data, qint64 size)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data, size) == size && file.commit();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
}

void MidiLibrary::init()
{
    muse::settings()->setDefaultValue(DEFAULT_SOUNDFONT, muse::Val(std::string()));
    QDir().mkpath(q(userSoundFontsDir()));
    QDir().mkpath(q(userPatternsDir()));
    QDir().mkpath(q(userSampledInstrumentsDir()));
    rescan();

    // Load the default SoundFont soon after startup, so the first play doesn't wait for it
    QTimer::singleShot(1500, [this]() {
        const std::string path = defaultSoundFont();
        if (!path.empty()) {
            const bool ok = notetracksynth::PreloadSoundFont(path);
            LOGI() << "Default MIDI SoundFont: " << path << (ok ? "" : " (failed to load)");
        } else {
            LOGW() << "No SoundFont installed: MIDI tracks will be silent";
        }
    });
}

std::vector<muse::io::path_t> MidiLibrary::soundFontDirs() const
{
    return { globalConfiguration()->appDataPath() + "/soundfonts", userSoundFontsDir() };
}

std::vector<muse::io::path_t> MidiLibrary::patternDirs() const
{
    return { globalConfiguration()->appDataPath() + "/patterns", userPatternsDir() };
}

muse::io::path_t MidiLibrary::userSoundFontsDir() const
{
    return globalConfiguration()->userAppDataPath() + "/SoundFonts";
}

muse::io::path_t MidiLibrary::userPatternsDir() const
{
    return globalConfiguration()->userAppDataPath() + "/Patterns";
}

muse::io::path_t MidiLibrary::userSampledInstrumentsDir() const
{
    return globalConfiguration()->userAppDataPath() + "/Sampled Instruments";
}

void MidiLibrary::rescan()
{
    std::vector<SoundFontFile> found;
    for (const muse::io::path_t& dir : soundFontDirs()) {
        QDir d(q(dir));
        if (!d.exists()) {
            continue;
        }
        const QFileInfoList files = d.entryInfoList(QDir::Files, QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo& fi : files) {
            const std::string name = fi.fileName().toStdString();
            if (!isSoundFontFileName(name)) {
                continue;
            }
            const bool duplicate = std::any_of(found.begin(), found.end(), [&](const SoundFontFile& f) {
                return toLower(f.name) == toLower(name);
            });
            if (!duplicate) {
                found.push_back({ name, fi.absoluteFilePath().toStdString() });
            }
        }
    }
    m_soundFonts = std::move(found);
    rescanSampledInstruments();
    m_soundFontsChanged.notify();
}

void MidiLibrary::rescanSampledInstruments()
{
    m_sampled.clear();
    m_customCategories.clear();
    const QDir root(q(userSampledInstrumentsDir()));
    if (!root.exists()) {
        return;
    }
    const QFileInfoList folders = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& folder : folders) {
        const std::string category = folder.fileName().toStdString();
        if (!familyForSampleFolder(category)) {
            m_customCategories.push_back(category);
        }
        const QFileInfoList files = QDir(folder.absoluteFilePath()).entryInfoList({ "*.sf2", "*.sf3" }, QDir::Files,
                                                                                    QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo& fi : files) {
            const QString stem = stemOf(fi.absoluteFilePath());
            const bool editable = QFileInfo::exists(stem + SOURCE_WAV_SUFFIX) && QFileInfo::exists(stem + SOURCE_JSON_SUFFIX);
            m_sampled.push_back({ category, fi.completeBaseName().toStdString(), fi.absoluteFilePath().toStdString(), editable });
        }
    }
}

std::vector<SampledInstrument> MidiLibrary::sampledInstruments() const
{
    return m_sampled;
}

std::vector<std::string> MidiLibrary::customSampleCategories() const
{
    return m_customCategories;
}

std::optional<SampledInstrument> MidiLibrary::sampledInstrument(const std::string& path) const
{
    for (const SampledInstrument& s : m_sampled) {
        if (s.path == path) {
            return s;
        }
    }
    return std::nullopt;
}

QString MidiLibrary::uniqueSampledPath(const QString& folderName, const QString& baseName, const QString& except) const
{
    const QDir root(q(userSampledInstrumentsDir()));
    const std::map<std::string, std::string> moves = readMoves();
    const QFileInfo exceptInfo(except);
    auto taken = [&](const QString& path) {
        if (!except.isEmpty() && QFileInfo(path).absoluteFilePath().compare(exceptInfo.absoluteFilePath(), Qt::CaseInsensitive) == 0) {
            return false;
        }
        // An old place of a moved instrument stays reserved, so projects that use it don't get another sound
        return QFileInfo::exists(path) || moves.count(root.relativeFilePath(path).toStdString()) > 0;
    };
    const QDir folder(root.absoluteFilePath(folderName));
    QString path = folder.absoluteFilePath(baseName + ".sf2");
    for (int n = 2; taken(path); ++n) {
        path = folder.absoluteFilePath(QString("%1 %2.sf2").arg(baseName).arg(n));
    }
    return path;
}

std::map<std::string, std::string> MidiLibrary::readMoves() const
{
    std::map<std::string, std::string> moves;
    const QJsonDocument doc = QJsonDocument::fromJson(readFile(QDir(q(userSampledInstrumentsDir())).absoluteFilePath(MOVES_FILE)));
    const QJsonObject o = doc.object();
    for (auto it = o.begin(); it != o.end(); ++it) {
        moves[it.key().toStdString()] = it.value().toString().toStdString();
    }
    return moves;
}

void MidiLibrary::writeMoves(const std::map<std::string, std::string>& moves) const
{
    QJsonObject o;
    for (const auto& [from, to] : moves) {
        o[QString::fromStdString(from)] = QString::fromStdString(to);
    }
    const QByteArray data = QJsonDocument(o).toJson(QJsonDocument::Indented);
    if (!writeFile(QDir(q(userSampledInstrumentsDir())).absoluteFilePath(MOVES_FILE), data.constData(), data.size())) {
        LOGW() << "Couldn't save the list of moved sampled instruments";
    }
}

muse::RetVal<std::string> MidiLibrary::saveSampledInstrument(const std::string& category, const std::string& name,
                                                             const SampledInstrumentFiles& files, const std::string& replacePath)
{
    QString path;
    if (!replacePath.empty()) {
        const muse::RetVal<std::string> moved = moveSampledInstrument(replacePath, category, name);
        if (!moved.ret) {
            return moved;
        }
        path = QString::fromStdString(moved.val);
    } else {
        //: Default folder of an instrument made from audio when no category was given
        const QString folderName = QString::fromStdString(safeFileName(category, muse::trc("miditrack", "My Samples")));
        const QString baseName = QString::fromStdString(safeFileName(name, "Sample"));
        if (!QDir(q(userSampledInstrumentsDir())).mkpath(folderName)) {
            return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The instrument folder could not be created."));
        }
        path = uniqueSampledPath(folderName, baseName);
    }

    const QString stem = stemOf(path);
    if (!writeFile(path, reinterpret_cast<const char*>(files.sf2.data()), static_cast<qint64>(files.sf2.size()))) {
        return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The instrument could not be saved."));
    }
    // What it was made from, for editing it later; the instrument works without these
    if (!files.sourceWav.empty()) {
        if (!writeFile(stem + SOURCE_WAV_SUFFIX, reinterpret_cast<const char*>(files.sourceWav.data()), static_cast<qint64>(files.sourceWav.size()))
            || !writeFile(stem + SOURCE_JSON_SUFFIX, files.settingsJson.data(), static_cast<qint64>(files.settingsJson.size()))) {
            LOGW() << "Couldn't save the source of the sampled instrument " << path;
        }
    }
    // Synths that loaded the old version of this file must load it again
    notetracksynth::ForgetSoundFont(path.toStdString());
    rescan();
    return muse::RetVal<std::string>::make_ok(path.toStdString());
}

muse::RetVal<std::string> MidiLibrary::moveSampledInstrument(const std::string& pathStd, const std::string& category,
                                                             const std::string& name)
{
    const QString path = QString::fromStdString(pathStd);
    if (!QFileInfo::exists(path)) {
        return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The instrument file is missing."));
    }
    const QDir root(q(userSampledInstrumentsDir()));
    const QFileInfo current(path);
    const QString folderName = QString::fromStdString(safeFileName(category, current.dir().dirName().toStdString()));
    const QString baseName = QString::fromStdString(safeFileName(name, current.completeBaseName().toStdString()));
    if (current.dir().dirName() == folderName && current.completeBaseName() == baseName) {
        return muse::RetVal<std::string>::make_ok(pathStd); // nothing to do
    }
    if (!root.mkpath(folderName)) {
        return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The instrument folder could not be created."));
    }
    const QString target = uniqueSampledPath(folderName, baseName, path);
    if (target != current.absoluteFilePath()) {
        // A case-only rename on Windows needs a detour through another name
        const QString temp = target + ".moving";
        QFile::remove(temp);
        if (!QFile::rename(path, temp) || !QFile::rename(temp, target)) {
            QFile::rename(temp, path);
            return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The instrument could not be renamed."));
        }
        for (const QString& suffix : { SOURCE_WAV_SUFFIX, SOURCE_JSON_SUFFIX }) {
            if (QFileInfo::exists(stemOf(path) + suffix)) {
                QFile::remove(stemOf(target) + suffix);
                QFile::rename(stemOf(path) + suffix, stemOf(target) + suffix);
            }
        }
    }

    // Remember the move; moves that led to the old place now lead to the new one
    const std::string from = root.relativeFilePath(path).toStdString();
    const std::string to = root.relativeFilePath(target).toStdString();
    std::map<std::string, std::string> moves = readMoves();
    for (auto& [oldPlace, newPlace] : moves) {
        if (newPlace == from) {
            newPlace = to;
        }
    }
    moves[from] = to;
    moves.erase(to);
    writeMoves(moves);

    notetracksynth::ForgetSoundFont(pathStd);
    rescan();
    return muse::RetVal<std::string>::make_ok(target.toStdString());
}

muse::Ret MidiLibrary::deleteSampledInstrument(const std::string& pathStd)
{
    const QString path = QString::fromStdString(pathStd);
    if (QFileInfo::exists(path) && !QFile::remove(path)) {
        return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The instrument could not be deleted."));
    }
    const QString stem = stemOf(path);
    QFile::remove(stem + SOURCE_WAV_SUFFIX);
    QFile::remove(stem + SOURCE_JSON_SUFFIX);

    // Drop an empty custom folder, so it leaves the category list too
    const QDir folder = QFileInfo(path).dir();
    if (!familyForSampleFolder(folder.dirName().toStdString()) && folder.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) {
        QDir(q(userSampledInstrumentsDir())).rmdir(folder.dirName());
    }
    notetracksynth::ForgetSoundFont(pathStd);
    rescan();
    return muse::make_ok();
}

SampledInstrumentFiles MidiLibrary::sampledInstrumentSource(const std::string& path) const
{
    SampledInstrumentFiles files;
    const QString stem = stemOf(QString::fromStdString(path));
    const QByteArray wav = readFile(stem + SOURCE_WAV_SUFFIX);
    const QByteArray json = readFile(stem + SOURCE_JSON_SUFFIX);
    if (!wav.isEmpty() && !json.isEmpty()) {
        files.sourceWav.assign(wav.begin(), wav.end());
        files.settingsJson = json.toStdString();
    }
    return files;
}

std::vector<SoundFontFile> MidiLibrary::soundFonts() const
{
    return m_soundFonts;
}

void MidiLibrary::rescanSoundFonts()
{
    rescan();
}

muse::async::Notification MidiLibrary::soundFontsChanged() const
{
    return m_soundFontsChanged;
}

std::string MidiLibrary::defaultSoundFont() const
{
    return chooseDefaultSoundFont(m_soundFonts, muse::settings()->value(DEFAULT_SOUNDFONT).toString());
}

void MidiLibrary::setDefaultSoundFont(const std::string& nameOrPath)
{
    muse::settings()->setSharedValue(DEFAULT_SOUNDFONT, muse::Val(storedNameFor(nameOrPath)));
    m_soundFontsChanged.notify();
}

std::string MidiLibrary::resolveSoundFont(const std::string& stored) const
{
    if (stored.rfind(SAMPLED_PREFIX, 0) == 0) {
        const QDir root(q(userSampledInstrumentsDir()));
        std::string relative = stored.substr(SAMPLED_PREFIX.size());
        // Renamed or moved since the project was saved: follow the moves (a few hops at most)
        if (!QFileInfo::exists(root.absoluteFilePath(QString::fromStdString(relative)))) {
            const std::map<std::string, std::string> moves = readMoves();
            for (int hop = 0; hop < 16; ++hop) {
                const auto it = moves.find(relative);
                if (it == moves.end()) {
                    break;
                }
                relative = it->second;
            }
        }
        return root.absoluteFilePath(QString::fromStdString(relative)).toStdString();
    }
    return au::miditrack::resolveSoundFont(m_soundFonts, stored, defaultSoundFont());
}

std::string MidiLibrary::storedNameFor(const std::string& path) const
{
    if (const auto sampled = sampledInstrument(path)) {
        const QString relative = QDir(q(userSampledInstrumentsDir())).relativeFilePath(QString::fromStdString(path));
        return SAMPLED_PREFIX + relative.toStdString();
    }
    for (const SoundFontFile& f : m_soundFonts) {
        if (f.path == path || toLower(f.name) == toLower(path)) {
            return f.name;
        }
    }
    return path;
}

std::vector<SoundFontInstrument> MidiLibrary::instruments(const std::string& path) const
{
    std::vector<SoundFontInstrument> result;
    for (const auto& preset : notetracksynth::ListPresets(path)) {
        result.push_back({ preset.bank, preset.program, preset.name });
    }
    return result;
}

muse::Ret MidiLibrary::importSoundFont(const muse::io::path_t& file)
{
    const QFileInfo fi(q(file));
    if (!fi.exists() || !isSoundFontFileName(fi.fileName().toStdString())) {
        return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "Choose a .sf2 or .sf3 SoundFont file."));
    }
    const QString target = q(userSoundFontsDir()) + "/" + fi.fileName();
    if (QFileInfo(target).absoluteFilePath() != fi.absoluteFilePath()) {
        QFile::remove(target);
        if (!QFile::copy(fi.absoluteFilePath(), target)) {
            return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The SoundFont could not be copied."));
        }
    }
    rescan();
    return muse::make_ok();
}

const std::map<std::string, PatternIndexEntry>& MidiLibrary::patternIndex(const QString& root) const
{
    const QFileInfo fi(QDir(root).absoluteFilePath("library.json"));
    CachedIndex& cached = m_patternIndexes[root];
    const QDateTime modified = fi.exists() ? fi.lastModified() : QDateTime();
    if (cached.modified != modified || (!modified.isValid() && !cached.entries.empty())) {
        cached.modified = modified;
        cached.entries = modified.isValid() ? parsePatternIndex(readFile(fi.absoluteFilePath()))
                         : std::map<std::string, PatternIndexEntry>();
    }
    return cached.entries;
}

void MidiLibrary::inferPatternFacts(MidiPattern& pattern) const
{
    pattern.role = patternRoleForKind(pattern.kind);
    pattern.source = "user";
    const QDateTime modified = QFileInfo(QString::fromStdString(pattern.path)).lastModified();
    CachedFacts& cached = m_patternFacts[pattern.path];
    if (cached.modified != modified) {
        cached.modified = modified;
        std::vector<PatternNote> notes;
        int beatsPerBar = 4;
        cached.facts = readPatternFileNotes(pattern.path, notes, beatsPerBar)
                       ? inferPatternTags(notes, beatsPerBar, isDrumPattern(pattern)) : PatternFacts {};
        cached.beatsPerBar = beatsPerBar;
        if (notes.empty()) {
            cached.facts.bars = 0;
        }
    }
    pattern.tags = cached.facts.tags;
    pattern.bars = cached.facts.bars;
    pattern.beatsPerBar = cached.beatsPerBar;
}

std::vector<MidiPattern> MidiLibrary::patterns() const
{
    std::vector<MidiPattern> result;
    for (const muse::io::path_t& dir : patternDirs()) {
        const QString root = q(dir);
        const auto& index = patternIndex(root);
        QDirIterator it(root, { "*.mid", "*.midi" }, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QFileInfo fi(it.next());
            auto [category, kind] = splitPatternFolder(QDir(root).relativeFilePath(fi.absolutePath()).toStdString());
            if (category.empty()) {
                //: Pattern library category for patterns that are not in a sub-folder
                category = muse::trc("miditrack", "Other");
            }
            MidiPattern pattern;
            pattern.category = category;
            pattern.kind = kind;
            pattern.name = patternDisplayName(fi.fileName().toStdString());
            pattern.path = fi.absoluteFilePath().toStdString();
            const auto entry = index.find(patternIndexKey(QDir(root).relativeFilePath(fi.absoluteFilePath()).toStdString()));
            if (entry != index.end()) {
                pattern.role = patternRoleForKind(kind);
                pattern.source = "generated";
                applyPatternIndexEntry(pattern, entry->second);
            } else {
                inferPatternFacts(pattern);
            }
            result.push_back(std::move(pattern));
        }
    }
    sortPatterns(result);
    return result;
}
