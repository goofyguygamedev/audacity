/*
* Audacity: A Digital Audio Editor
*
* daw/main: the Sound packs window (ADR-0022)
*/
#include "soundpacksmodel.h"

#include <QDesktopServices>
#include <QDir>
#include <QUrl>

#include "framework/global/translation.h"

using namespace au::projectscene;
using namespace au::soundpacks;

SoundPacksModel::SoundPacksModel(QObject* parent)
    : QAbstractListModel(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

void SoundPacksModel::load()
{
    if (!soundPacks()) {
        return;
    }
    beginResetModel();
    m_packs = soundPacks()->packs();
    m_states.clear();
    for (const SoundPack& p : m_packs) {
        m_states.push_back(soundPacks()->state(p.id));
    }
    endResetModel();
    soundPacks()->changed().onNotify(this, [this]() { refresh(); }, muse::async::Asyncable::Mode::SetReplace);
    emit summaryChanged();
}

void SoundPacksModel::refresh()
{
    bool summary = false;
    for (size_t i = 0; i < m_packs.size(); ++i) {
        const SoundPackState s = soundPacks()->state(m_packs[i].id);
        const SoundPackState& old = m_states[i];
        if (s.status != old.status || s.received != old.received || s.total != old.total || s.error != old.error) {
            summary = summary || s.status != old.status;
            m_states[i] = s;
            emit dataChanged(index(static_cast<int>(i)), index(static_cast<int>(i)));
        }
    }
    if (summary) {
        emit summaryChanged();
    }
}

int SoundPacksModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_packs.size());
}

QString SoundPacksModel::sizeText(int64_t bytes)
{
    if (bytes >= 1000LL * 1000 * 1000) {
        //: A file size in gigabytes
        return muse::qtrc("projectscene", "%1 GB").arg(bytes / 1e9, 0, 'f', 1);
    }
    //: A file size in megabytes
    return muse::qtrc("projectscene", "%1 MB").arg(std::max<int64_t>(1, (bytes + 500000) / 1000000));
}

QVariant SoundPacksModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= static_cast<int>(m_packs.size())) {
        return {};
    }
    const SoundPack& p = m_packs[static_cast<size_t>(index.row())];
    const SoundPackState& s = m_states[static_cast<size_t>(index.row())];
    switch (role) {
    case IdRole: return QString::fromStdString(p.id);
    case NameRole: return QString::fromStdString(p.name);
    case CategoryRole: return QString::fromStdString(p.category);
    case DescriptionRole: return QString::fromStdString(p.description);
    case AuthorRole: return QString::fromStdString(p.author);
    case LicenseRole: return QString::fromStdString(p.license);
    case LicenseUrlRole: return QString::fromStdString(p.licenseUrl);
    case HomepageRole: return QString::fromStdString(p.homepage);
    case SizeTextRole: return sizeText(p.size);
    case HighlightsRole: {
        QStringList list;
        for (const std::string& h : p.highlights) {
            list << QString::fromStdString(h);
        }
        return list;
    }
    case StatusRole: return static_cast<int>(s.status);
    case ProgressRole: return s.total > 0 ? static_cast<double>(s.received) / static_cast<double>(s.total) : 0.0;
    case ProgressTextRole:
        //: Download progress of a sound pack; %1 and %2 are sizes ("12 MB", "148 MB")
        return muse::qtrc("projectscene", "%1 of %2").arg(sizeText(s.received), sizeText(s.total > 0 ? s.total : p.size));
    case ErrorRole: return QString::fromStdString(s.error);
    }
    return {};
}

QHash<int, QByteArray> SoundPacksModel::roleNames() const
{
    return {
        { IdRole, "packId" }, { NameRole, "name" }, { CategoryRole, "category" }, { DescriptionRole, "description" },
        { AuthorRole, "author" }, { LicenseRole, "license" }, { LicenseUrlRole, "licenseUrl" }, { HomepageRole, "homepage" },
        { SizeTextRole, "sizeText" }, { HighlightsRole, "highlights" }, { StatusRole, "status" }, { ProgressRole, "progress" },
        { ProgressTextRole, "progressText" }, { ErrorRole, "error" },
    };
}

void SoundPacksModel::download(int row)
{
    if (soundPacks() && row >= 0 && row < static_cast<int>(m_packs.size())) {
        soundPacks()->download(m_packs[static_cast<size_t>(row)].id);
    }
}

void SoundPacksModel::cancel(int row)
{
    if (soundPacks() && row >= 0 && row < static_cast<int>(m_packs.size())) {
        soundPacks()->cancel(m_packs[static_cast<size_t>(row)].id);
    }
}

void SoundPacksModel::remove(int row)
{
    if (!soundPacks() || !interactive() || row < 0 || row >= static_cast<int>(m_packs.size())) {
        return;
    }
    const SoundPack pack = m_packs[static_cast<size_t>(row)];
    //: Asked before removing a downloaded sound pack; %1 is its name
    const std::string title = muse::qtrc("projectscene", "Remove “%1”?").arg(QString::fromStdString(pack.name)).toStdString();
    const std::string text = muse::trc("projectscene", "The SoundFont is deleted from your computer. MIDI tracks that use it, "
                                                       "in any project, become silent until you download it again or pick another sound.");
    const int removeButton = int(muse::IInteractive::Button::CustomButton) + 1;
    auto promise = interactive()->warning(title, text,
                                          { interactive()->buttonData(muse::IInteractive::Button::Cancel),
                                            muse::IInteractive::ButtonData(removeButton, muse::trc("projectscene", "Remove"), true) },
                                          int(muse::IInteractive::Button::Cancel), { muse::IInteractive::Option::WithIcon },
                                          muse::trc("projectscene", "Sound packs"));
    promise.onResolve(this, [this, id = pack.id, removeButton](const muse::IInteractive::Result& res) {
        if (res.button() == removeButton && soundPacks()) {
            soundPacks()->remove(id);
        }
    });
}

QString SoundPacksModel::installDir() const
{
    return soundPacks() ? QDir::toNativeSeparators(soundPacks()->installDir().toQString()) : QString();
}

QString SoundPacksModel::installedSummary() const
{
    int count = 0;
    for (const SoundPackState& s : m_states) {
        if (s.status == SoundPackStatus::Installed || s.status == SoundPackStatus::BuiltIn) {
            ++count;
        }
    }
    //: Sound packs window: how many of the listed packs are on this computer
    return muse::qtrc("projectscene", "%1 of %n pack(s) on this computer", nullptr, static_cast<int>(m_packs.size())).arg(count);
}

void SoundPacksModel::openFolder()
{
    if (soundPacks()) {
        QDir().mkpath(soundPacks()->installDir().toQString());
        QDesktopServices::openUrl(QUrl::fromLocalFile(soundPacks()->installDir().toQString()));
    }
}

void SoundPacksModel::openLink(const QString& url)
{
    if (url.startsWith("https://")) {
        QDesktopServices::openUrl(QUrl(url));
    }
}

QString SoundPacksModel::categoryAt(int row) const
{
    return row >= 0 && row < static_cast<int>(m_packs.size()) ? QString::fromStdString(m_packs[static_cast<size_t>(row)].category)
           : QString();
}
