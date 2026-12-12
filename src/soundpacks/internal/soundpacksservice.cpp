/*
* Audacity: A Digital Audio Editor
*
* daw/main: optional sound packs (ADR-0022)
*/
#include "soundpacksservice.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QUrl>

#include "framework/global/async/async.h"
#include "framework/global/log.h"
#include "framework/global/translation.h"

using namespace au::soundpacks;

namespace {
QString q(const muse::io::path_t& p)
{
    return p.toQString();
}

QString sha256Of(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f)) {
        return {};
    }
    return QString::fromLatin1(hash.result().toHex());
}
}

void SoundPacksService::ensureLoaded() const
{
    if (m_loaded) {
        return;
    }
    m_loaded = true;
    const QString path = q(globalConfiguration()->appDataPath()) + "/soundpacks/catalog.json";
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        LOGW() << "no sound pack catalogue at " << path;
        return;
    }
    int skipped = 0;
    m_packs = parseSoundPackCatalog(f.readAll(), &skipped);
    if (skipped > 0) {
        LOGW() << "sound pack catalogue: skipped " << skipped << " bad entries";
    }
}

std::vector<SoundPack> SoundPacksService::packs() const
{
    ensureLoaded();
    return m_packs;
}

const SoundPack* SoundPacksService::find(const std::string& id) const
{
    ensureLoaded();
    for (const SoundPack& p : m_packs) {
        if (p.id == id) {
            return &p;
        }
    }
    return nullptr;
}

muse::io::path_t SoundPacksService::installDir() const
{
    return midiLibrary() ? midiLibrary()->userSoundFontsDir() : globalConfiguration()->userAppDataPath() + "/SoundFonts";
}

QString SoundPacksService::installedPath(const SoundPack& pack) const
{
    return q(installDir()) + "/" + QString::fromStdString(pack.file);
}

QString SoundPacksService::builtInPath(const SoundPack& pack) const
{
    return q(globalConfiguration()->appDataPath()) + "/soundfonts/" + QString::fromStdString(pack.file);
}

SoundPackState SoundPacksService::state(const std::string& id) const
{
    const SoundPack* pack = find(id);
    if (!pack) {
        return {};
    }
    const auto it = m_progress.find(id);
    if (it != m_progress.end() && it->second.status == SoundPackStatus::Downloading) {
        return it->second;
    }
    SoundPackState s;
    if (QFileInfo::exists(builtInPath(*pack))) {
        s.status = SoundPackStatus::BuiltIn;
    } else if (QFileInfo::exists(installedPath(*pack))) {
        s.status = SoundPackStatus::Installed;
    } else if (it != m_progress.end()) {
        s = it->second; // failed
    }
    return s;
}

void SoundPacksService::download(const std::string& id)
{
    const SoundPack* pack = find(id);
    if (!pack || m_active.count(id) || !networkManagerCreator()) {
        return;
    }
    QDir().mkpath(q(installDir()));
    auto file = std::make_shared<QFile>(installedPath(*pack) + ".part"); // the manager opens it (truncating)
    Active active;
    active.manager = networkManagerCreator()->makeNetworkManager();
    active.file = file;
    muse::RetVal<muse::Progress> started = active.manager->get(QUrl(QString::fromStdString(pack->url)),
                                                               std::static_pointer_cast<QIODevice>(file));
    if (!started.ret) {
        file->close();
        file->remove();
        fail(id, muse::trc("soundpacks", "Couldn't start the download (is the SoundFonts folder writable?)"));
        return;
    }
    active.progress = started.val;
    m_progress[id] = { SoundPackStatus::Downloading, 0, pack->size, {} };
    m_active[id] = active;

    started.val.progressChanged().onReceive(this, [this, id](int64_t current, int64_t total, const std::string&) {
        auto it = m_progress.find(id);
        if (it != m_progress.end() && it->second.status == SoundPackStatus::Downloading) {
            it->second.received = current;
            if (total > 0) {
                it->second.total = total;
            }
            m_changed.notify();
        }
    });
    started.val.finished().onReceive(this, [this, id](const muse::ProgressResult& result) {
        finish(id, result);
    });
    m_changed.notify();
}

void SoundPacksService::finish(const std::string& id, const muse::ProgressResult& result)
{
    auto it = m_active.find(id);
    if (it == m_active.end()) {
        return;
    }
    std::shared_ptr<QFile> file = it->second.file;
    const bool canceled = it->second.progress.isCanceled();
    // This may run inside the network manager's own slot: let it go once that returns
    muse::async::Async::call(this, [manager = it->second.manager]() {});
    m_active.erase(it);
    file->close();
    const QString part = file->fileName();
    const SoundPack* pack = find(id);

    if (canceled) {
        QFile::remove(part);
        m_progress.erase(id);
        m_changed.notify();
        return;
    }
    if (!result.ret || !pack) {
        QFile::remove(part);
        fail(id, result.ret.text().empty() ? muse::trc("soundpacks", "The download failed") : result.ret.text());
        return;
    }
    if (QFileInfo(part).size() != pack->size || sha256Of(part).toStdString() != pack->sha256) {
        QFile::remove(part);
        fail(id, muse::trc("soundpacks", "The downloaded file isn't the expected one, so it wasn't installed"));
        return;
    }
    const QString target = installedPath(*pack);
    QFile::remove(target);
    if (!QFile::rename(part, target)) {
        QFile::remove(part);
        fail(id, muse::trc("soundpacks", "Couldn't save the file in the SoundFonts folder"));
        return;
    }
    QSaveFile note(target + ".license.txt");
    if (note.open(QIODevice::WriteOnly)) {
        note.write(QByteArray::fromStdString(soundPackLicenseText(*pack)));
        note.commit();
    }
    m_progress.erase(id);
    if (midiLibrary()) {
        midiLibrary()->rescanSoundFonts();
    }
    m_changed.notify();
}

void SoundPacksService::fail(const std::string& id, const std::string& error)
{
    LOGW() << "sound pack " << id << ": " << error;
    m_progress[id] = { SoundPackStatus::Failed, 0, 0, error };
    m_changed.notify();
}

void SoundPacksService::cancel(const std::string& id)
{
    auto it = m_active.find(id);
    if (it != m_active.end()) {
        it->second.progress.cancel(); // the manager aborts; finish() cleans up
    }
}

void SoundPacksService::cancelAll()
{
    std::vector<std::string> ids;
    for (const auto& [id, active] : m_active) {
        ids.push_back(id);
    }
    for (const std::string& id : ids) {
        cancel(id);
    }
}

bool SoundPacksService::remove(const std::string& id)
{
    const SoundPack* pack = find(id);
    if (!pack || m_active.count(id) || state(id).status != SoundPackStatus::Installed) {
        return false;
    }
    const QString target = installedPath(*pack);
    if (!QFile::remove(target)) {
        return false;
    }
    QFile::remove(target + ".license.txt");
    m_progress.erase(id);
    if (midiLibrary()) {
        midiLibrary()->rescanSoundFonts();
    }
    m_changed.notify();
    return true;
}

muse::async::Notification SoundPacksService::changed() const
{
    return m_changed;
}
