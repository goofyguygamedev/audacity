/*
* Audacity: A Digital Audio Editor
*
* daw/main: the Library panel: search, filter, preview and add patterns (ADR-0021)
*/
#pragma once

#include <QAbstractListModel>
#include <QQmlParserStatus>
#include <QStringList>
#include <QVariantList>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/interactive/iinteractive.h"
#include "framework/rcommand/icommanddispatcher.h"

#include "context/iglobalcontext.h"
#include "playback/iplayback.h"
#include "trackedit/iselectioncontroller.h"
#include "trackedit/internal/itracknavigationcontroller.h"
#include "miditrack/imidilibrary.h"
#include "miditrack/ipatternactions.h"
#include "musiclibrary/ilibraryfavourites.h"
#include "musiclibrary/librarysearch.h"

namespace au::projectscene {
class LibraryPanelModel : public QAbstractListModel, public QQmlParserStatus, public muse::Contextable,
    public muse::async::Asyncable
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)

    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY filterChanged)
    Q_PROPERTY(QString genre READ genre WRITE setGenre NOTIFY filterChanged)
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY filterChanged)
    Q_PROPERTY(QStringList tags READ tags NOTIFY filterChanged)
    //! 0 = everything, 1 = favourites, 2 = recently added
    Q_PROPERTY(int collection READ collection WRITE setCollection NOTIFY filterChanged)
    //! Only patterns in the project's time signature (beats per bar)
    Q_PROPERTY(bool fitsProject READ fitsProject WRITE setFitsProject NOTIFY filterChanged)
    Q_PROPERTY(bool hasFilters READ hasFilters NOTIFY filterChanged)

    Q_PROPERTY(QVariantList genres READ genres NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList kinds READ kinds NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList tagPairs READ tagPairs CONSTANT)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY libraryChanged)
    Q_PROPERTY(int resultCount READ resultCount NOTIFY resultsChanged)

    Q_PROPERTY(QString targetTrackName READ targetTrackName NOTIFY targetChanged)
    Q_PROPERTY(bool projectOpen READ projectOpen NOTIFY targetChanged)

    muse::GlobalInject<miditrack::IMidiLibrary> midiLibrary;
    muse::GlobalInject<musiclibrary::ILibraryFavourites> favourites;

    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<playback::IPlayback> playback{ this };
    muse::ContextInject<trackedit::ISelectionController> selectionController{ this };
    muse::ContextInject<trackedit::ITrackNavigationController> trackNavigationController{ this };
    muse::ContextInject<miditrack::IPatternActions> patternActions{ this };
    muse::ContextInject<muse::IInteractive> interactive{ this };
    muse::ContextInject<muse::rcommand::ICommandDispatcher> dispatcher{ this };

public:
    explicit LibraryPanelModel(QObject* parent = nullptr);

    enum Roles {
        NameRole = Qt::UserRole + 1,
        GenreRole,
        KindRole,
        DetailsRole,
        TagsRole,
        FavouriteRole,
        PreviewingRole,
        RecordedRole,
    };

    QVariant data(const QModelIndex& index, int role) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;

    void classBegin() override;
    void componentComplete() override {}

    QString searchText() const { return m_searchText; }
    void setSearchText(const QString& text);
    QString genre() const { return m_genre; }
    void setGenre(const QString& genre);
    QString kind() const { return m_kind; }
    void setKind(const QString& kind);
    QStringList tags() const { return m_tags; }
    int collection() const { return m_collection; }
    void setCollection(int collection);
    bool fitsProject() const { return m_fitsProject; }
    void setFitsProject(bool fits);
    bool hasFilters() const;

    QVariantList genres() const;
    QVariantList kinds() const;
    QVariantList tagPairs() const;
    int totalCount() const { return static_cast<int>(m_items.size()); }
    int resultCount() const { return static_cast<int>(m_rows.size()); }

    QString targetTrackName() const;
    bool projectOpen() const;

    //! Re-reads the patterns (cheap: the library is cached); the panel calls it when it is shown
    Q_INVOKABLE void reload();
    Q_INVOKABLE void toggleTag(const QString& tag);
    Q_INVOKABLE void clearFilters();

    Q_INVOKABLE void togglePreview(int row);
    Q_INVOKABLE void stopPreview();
    //! Adds the pattern to the highlighted MIDI track (a new MIDI track if there is none) at the play position
    Q_INVOKABLE void addToTrack(int row);
    Q_INVOKABLE void toggleFavourite(int row);

signals:
    void filterChanged();
    void libraryChanged();
    void resultsChanged();
    void targetChanged();
    //! The search text was cleared from here (a genre opened from a track menu): clear the box too
    void searchCleared();

private:
    void takeGenreRequest();
    void listenToProject();
    void updateTarget();
    void refilter();
    const miditrack::MidiPattern* patternAt(int row) const;
    trackedit::TrackId targetTrack() const;

    std::vector<miditrack::MidiPattern> m_patterns;
    std::vector<musiclibrary::LibraryItem> m_items;
    std::vector<size_t> m_rows;

    QString m_searchText;
    QString m_genre;
    QString m_kind;
    QStringList m_tags;
    int m_collection = 0;
    bool m_fitsProject = false;

    trackedit::TrackId m_target = trackedit::INVALID_TRACK;
    std::string m_previewing; //!< path
};
}
