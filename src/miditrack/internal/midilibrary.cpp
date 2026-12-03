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
#include <QTimer>

#include "framework/global/log.h"
#include "framework/global/settings.h"
#include "framework/global/translation.h"

#include "au3-note-track/NoteTrackSynth.h"

using namespace au::miditrack;

namespace {
const muse::Settings::Key DEFAULT_SOUNDFONT("miditrack", "miditrack/defaultSoundFont");

QString q(const muse::io::path_t& p)
{
    return p.toQString();
}
}

void MidiLibrary::init()
{
    muse::settings()->setDefaultValue(DEFAULT_SOUNDFONT, muse::Val(std::string()));
    QDir().mkpath(q(userSoundFontsDir()));
    QDir().mkpath(q(userPatternsDir()));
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
    m_soundFontsChanged.notify();
}

std::vector<SoundFontFile> MidiLibrary::soundFonts() const
{
    return m_soundFonts;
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
    return au::miditrack::resolveSoundFont(m_soundFonts, stored, defaultSoundFont());
}

std::string MidiLibrary::storedNameFor(const std::string& path) const
{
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

std::vector<MidiPattern> MidiLibrary::patterns() const
{
    std::vector<MidiPattern> result;
    for (const muse::io::path_t& dir : patternDirs()) {
        const QString root = q(dir);
        QDirIterator it(root, { "*.mid", "*.midi" }, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QFileInfo fi(it.next());
            QString category = QDir(root).relativeFilePath(fi.absolutePath());
            if (category == ".") {
                //: Pattern library category for patterns that are not in a sub-folder
                category = muse::qtrc("miditrack", "Other");
            }
            result.push_back({ category.toStdString(), patternDisplayName(fi.fileName().toStdString()),
                               fi.absoluteFilePath().toStdString() });
        }
    }
    std::sort(result.begin(), result.end(), [](const MidiPattern& a, const MidiPattern& b) {
        return a.category != b.category ? a.category < b.category : a.path < b.path;
    });
    return result;
}
