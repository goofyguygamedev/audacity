/*
* Audacity: A Digital Audio Editor
*
* daw/main: the Sound packs window: optional SoundFonts to download, install and remove (ADR-0022)
*/
#pragma once

#include <QAbstractListModel>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/interactive/iinteractive.h"

#include "soundpacks/isoundpacks.h"

namespace au::projectscene {
class SoundPacksModel : public QAbstractListModel, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    Q_PROPERTY(QString installDir READ installDir CONSTANT)
    Q_PROPERTY(QString installedSummary READ installedSummary NOTIFY summaryChanged)

    muse::GlobalInject<soundpacks::ISoundPacks> soundPacks;
    muse::ContextInject<muse::IInteractive> interactive{ this };

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        CategoryRole,
        DescriptionRole,
        AuthorRole,
        LicenseRole,
        LicenseUrlRole,
        HomepageRole,
        SizeTextRole,
        HighlightsRole,
        StatusRole,   //!< 0 available, 1 downloading, 2 installed, 3 built in, 4 failed
        ProgressRole, //!< 0..1 while downloading
        ProgressTextRole,
        ErrorRole,
    };

    explicit SoundPacksModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void load();
    Q_INVOKABLE void download(int row);
    Q_INVOKABLE void cancel(int row);
    Q_INVOKABLE void remove(int row);
    Q_INVOKABLE void openFolder();
    Q_INVOKABLE void openLink(const QString& url);
    Q_INVOKABLE QString categoryAt(int row) const;

    QString installDir() const;
    QString installedSummary() const;

    //! "32 MB", "1.3 GB"
    static QString sizeText(int64_t bytes);

signals:
    void summaryChanged();

private:
    void refresh();

    std::vector<soundpacks::SoundPack> m_packs;
    std::vector<soundpacks::SoundPackState> m_states;
};
}
