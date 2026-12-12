/*
* Audacity: A Digital Audio Editor
*
* daw/main: the Library panel: search, filter, preview and add patterns (ADR-0021)
*/
#include "librarypanelmodel.h"

#include <algorithm>
#include <map>

#include <QFileInfo>

#include "framework/global/translation.h"

#include "miditrack/miditrackcommands.h"
#include "miditrack/miditracktypes.h"

using namespace au::projectscene;
using namespace au::miditrack;
using namespace au::musiclibrary;

namespace {
//! The tags a row shows, most telling first
const std::vector<std::string>& shownTagOrder()
{
    static const std::vector<std::string> order { "human", "fill", "sustained", "relaxed", "intense", "dark", "cheerful",
                                                  "busy", "sparse", "rhythmic", "electronic", "acoustic" };
    return order;
}

QString tagTitle(const std::string& tag)
{
    //: A pattern descriptor in the Library panel: calm, low-energy
    if (tag == "relaxed") { return muse::qtrc("projectscene", "Relaxed"); }
    //: A pattern descriptor in the Library panel: loud, high-energy
    if (tag == "intense") { return muse::qtrc("projectscene", "Intense"); }
    //: A pattern descriptor in the Library panel: long, held notes
    if (tag == "sustained") { return muse::qtrc("projectscene", "Sustained"); }
    //: A pattern descriptor in the Library panel: short, rhythmic notes
    if (tag == "rhythmic") { return muse::qtrc("projectscene", "Rhythmic"); }
    //: A pattern descriptor in the Library panel: few notes
    if (tag == "sparse") { return muse::qtrc("projectscene", "Sparse"); }
    //: A pattern descriptor in the Library panel: many notes
    if (tag == "busy") { return muse::qtrc("projectscene", "Busy"); }
    //: A pattern descriptor in the Library panel: major, happy-sounding
    if (tag == "cheerful") { return muse::qtrc("projectscene", "Cheerful"); }
    //: A pattern descriptor in the Library panel: minor, sad or moody
    if (tag == "dark") { return muse::qtrc("projectscene", "Dark"); }
    //: A pattern descriptor in the Library panel: suits acoustic instruments
    if (tag == "acoustic") { return muse::qtrc("projectscene", "Acoustic"); }
    //: A pattern descriptor in the Library panel: suits synths and drum machines
    if (tag == "electronic") { return muse::qtrc("projectscene", "Electronic"); }
    //: A pattern descriptor in the Library panel: one note at a time
    if (tag == "single") { return muse::qtrc("projectscene", "Single notes"); }
    //: A pattern descriptor in the Library panel: chords, several notes at once
    if (tag == "ensemble") { return muse::qtrc("projectscene", "Chordal"); }
    //: A pattern descriptor in the Library panel: played by a real drummer
    if (tag == "human") { return muse::qtrc("projectscene", "Live played"); }
    //: A pattern descriptor in the Library panel: a drum fill or break
    if (tag == "fill") { return muse::qtrc("projectscene", "Fill"); }
    return QString::fromStdString(tag);
}

QString kindTitle(const std::string& kind, bool plural)
{
    const std::string k = toLower(kind);
    if (k == "drums") { return muse::qtrc("projectscene", "Drums"); }
    if (k == "bass") { return muse::qtrc("projectscene", "Bass"); }
    if (k == "chords") { return muse::qtrc("projectscene", "Chords"); }
    //: Kind of a preset MIDI pattern: held chords (plural is the filter, singular the row)
    if (k == "pads") { return plural ? muse::qtrc("projectscene", "Pads") : muse::qtrc("projectscene", "Pad"); }
    //: Kind of a preset MIDI pattern: long held low notes
    if (k == "drones") { return plural ? muse::qtrc("projectscene", "Drones") : muse::qtrc("projectscene", "Drone"); }
    if (k == "melodies") { return plural ? muse::qtrc("projectscene", "Melodies") : muse::qtrc("projectscene", "Melody"); }
    if (k == "arpeggios") { return plural ? muse::qtrc("projectscene", "Arpeggios") : muse::qtrc("projectscene", "Arpeggio"); }
    return QString::fromStdString(kind);
}

const std::vector<std::pair<std::string, std::string> >& tagPairList()
{
    static const std::vector<std::pair<std::string, std::string> > pairs {
        { "relaxed", "intense" }, { "sustained", "rhythmic" }, { "sparse", "busy" }, { "cheerful", "dark" },
        { "acoustic", "electronic" }, { "single", "ensemble" }, { "human", "fill" },
    };
    return pairs;
}

//! The other half of a descriptor pair ("" for human/fill, which can both be on)
std::string oppositeTag(const std::string& tag)
{
    for (const auto& [a, b] : tagPairList()) {
        if (a == "human") {
            continue;
        }
        if (tag == a) {
            return b;
        }
        if (tag == b) {
            return a;
        }
    }
    return {};
}
}

LibraryPanelModel::LibraryPanelModel(QObject* parent)
    : QAbstractListModel(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

void LibraryPanelModel::classBegin()
{
    if (globalContext()) {
        globalContext()->currentTrackeditProjectChanged().onNotify(this, [this]() {
            listenToProject();
            updateTarget();
            if (m_fitsProject) {
                refilter();
            }
        });
    }
    if (selectionController()) {
        selectionController()->selectedTracksChanged().onReceive(this, [this](const au::trackedit::TrackIdList&) { updateTarget(); });
    }
    if (trackNavigationController()) {
        trackNavigationController()->focusedTrackChanged().onReceive(this, [this](au::trackedit::TrackId, bool) { updateTarget(); });
    }
    if (patternActions()) {
        patternActions()->previewChanged().onNotify(this, [this]() {
            m_previewing = patternActions()->previewingPattern();
            if (!m_rows.empty()) {
                emit dataChanged(index(0), index(static_cast<int>(m_rows.size()) - 1), { PreviewingRole });
            }
        });
    }
    if (favourites()) {
        favourites()->changed().onNotify(this, [this]() {
            if (m_collection != 0) {
                refilter();
            } else if (!m_rows.empty()) {
                emit dataChanged(index(0), index(static_cast<int>(m_rows.size()) - 1), { FavouriteRole });
            }
        });
    }
    if (patternActions()) {
        patternActions()->libraryGenreRequested().onNotify(this, [this]() { takeGenreRequest(); });
    }
    listenToProject();
    updateTarget();
    reload();
    takeGenreRequest();
}

void LibraryPanelModel::takeGenreRequest()
{
    const auto request = patternActions() ? patternActions()->takeLibraryGenreRequest() : std::nullopt;
    if (!request) {
        return;
    }
    // "All N <genre> patterns…" in a track's pattern menu: that genre, nothing else
    m_searchText.clear();
    m_kind.clear();
    m_tags.clear();
    m_collection = 0;
    m_fitsProject = false;
    m_genre = QString::fromStdString(*request);
    emit searchCleared();
    emit filterChanged();
    refilter();
}

void LibraryPanelModel::listenToProject()
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project) {
        return;
    }
    project->tracksChanged().onReceive(this, [this](const std::vector<au::trackedit::Track>&) { updateTarget(); },
                                       muse::async::Asyncable::Mode::SetReplace);
    project->trackRemoved().onReceive(this, [this](const au::trackedit::Track&) { updateTarget(); },
                                      muse::async::Asyncable::Mode::SetReplace);
    project->timeSignatureChanged().onReceive(this, [this](const au::trackedit::TimeSignature&) {
        if (m_fitsProject) {
            refilter();
        }
    }, muse::async::Asyncable::Mode::SetReplace);
}

void LibraryPanelModel::reload()
{
    if (!midiLibrary()) {
        return;
    }
    std::vector<MidiPattern> patterns = midiLibrary()->patterns();
    if (patterns.size() == m_patterns.size()
        && std::equal(patterns.begin(), patterns.end(), m_patterns.begin(),
                      [](const MidiPattern& a, const MidiPattern& b) { return a.path == b.path && a.tags == b.tags; })) {
        return;
    }
    m_patterns = std::move(patterns);
    m_items.clear();
    m_items.reserve(m_patterns.size());
    for (const MidiPattern& p : m_patterns) {
        LibraryItem item;
        item.key = libraryKey(p.category, p.kind, QFileInfo(QString::fromStdString(p.path)).fileName().toStdString());
        item.name = p.name;
        item.genre = p.category;
        item.kind = p.kind;
        item.role = p.role;
        item.source = p.source;
        item.tags = p.tags;
        item.bars = p.bars;
        item.beatsPerBar = p.beatsPerBar;
        m_items.push_back(std::move(item));
    }
    emit libraryChanged();
    refilter();
}

void LibraryPanelModel::refilter()
{
    LibraryFilter filter;
    filter.text = m_searchText.toStdString();
    filter.genre = m_genre.toStdString();
    filter.kind = m_kind.toStdString();
    for (const QString& tag : m_tags) {
        filter.tags.push_back(tag.toStdString());
    }
    if (m_fitsProject) {
        const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
        filter.beatsPerBar = project ? project->timeSignature().upper : 0;
    }

    std::vector<size_t> candidates;
    if (m_collection == 1 && favourites()) {
        for (size_t i = 0; i < m_items.size(); ++i) {
            if (favourites()->isFavourite(m_items[i].key)) {
                candidates.push_back(i);
            }
        }
    } else if (m_collection == 2 && favourites()) {
        std::map<std::string, size_t> byKey;
        for (size_t i = 0; i < m_items.size(); ++i) {
            byKey.emplace(m_items[i].key, i);
        }
        for (const std::string& key : favourites()->recent()) {
            if (const auto it = byKey.find(key); it != byKey.end()) {
                candidates.push_back(it->second);
            }
        }
    } else {
        candidates = allIndices(m_items);
    }

    beginResetModel();
    m_rows = searchLibrary(m_items, filter, candidates);
    endResetModel();
    emit resultsChanged();
}

QVariant LibraryPanelModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_rows.size())) {
        return {};
    }
    const size_t i = m_rows[static_cast<size_t>(index.row())];
    const MidiPattern& p = m_patterns[i];
    const LibraryItem& item = m_items[i];
    switch (role) {
    case NameRole: return QString::fromStdString(p.name);
    case GenreRole: return QString::fromStdString(p.category);
    case KindRole: return kindTitle(p.kind, false);
    case DetailsRole: {
        QStringList parts;
        parts << kindTitle(p.kind, false);
        if (p.bars > 0) {
            //: Length of a pattern in the Library panel
            parts << muse::qtrc("projectscene", "%n bar(s)", nullptr, p.bars);
        }
        if (p.beatsPerBar > 0 && p.beatsPerBar != 4) {
            parts << QString("%1/4").arg(p.beatsPerBar);
        }
        return parts.join(QStringLiteral(" · "));
    }
    case TagsRole: {
        QStringList shown;
        for (const std::string& tag : shownTagOrder()) {
            if (std::find(item.tags.begin(), item.tags.end(), tag) != item.tags.end()) {
                shown << tagTitle(tag);
                if (shown.size() == 3) {
                    break;
                }
            }
        }
        return shown;
    }
    case FavouriteRole: return favourites() && favourites()->isFavourite(item.key);
    case PreviewingRole: return !m_previewing.empty() && m_previewing == p.path;
    case RecordedRole: return p.source == "recorded";
    default: return {};
    }
}

int LibraryPanelModel::rowCount(const QModelIndex&) const
{
    return static_cast<int>(m_rows.size());
}

QHash<int, QByteArray> LibraryPanelModel::roleNames() const
{
    return {
        { NameRole, "name" },
        { GenreRole, "genre" },
        { KindRole, "kind" },
        { DetailsRole, "details" },
        { TagsRole, "tags" },
        { FavouriteRole, "favourite" },
        { PreviewingRole, "previewing" },
        { RecordedRole, "recorded" },
    };
}

void LibraryPanelModel::setSearchText(const QString& text)
{
    if (text == m_searchText) {
        return;
    }
    m_searchText = text;
    emit filterChanged();
    refilter();
}

void LibraryPanelModel::setGenre(const QString& genre)
{
    if (genre == m_genre) {
        return;
    }
    m_genre = genre;
    emit filterChanged();
    refilter();
}

void LibraryPanelModel::setKind(const QString& kind)
{
    if (kind == m_kind) {
        return;
    }
    m_kind = kind;
    emit filterChanged();
    refilter();
}

void LibraryPanelModel::setCollection(int collection)
{
    collection = std::clamp(collection, 0, 2);
    if (collection == m_collection) {
        return;
    }
    m_collection = collection;
    emit filterChanged();
    refilter();
}

void LibraryPanelModel::setFitsProject(bool fits)
{
    if (fits == m_fitsProject) {
        return;
    }
    m_fitsProject = fits;
    emit filterChanged();
    refilter();
}

bool LibraryPanelModel::hasFilters() const
{
    return !m_searchText.isEmpty() || !m_genre.isEmpty() || !m_kind.isEmpty() || !m_tags.isEmpty() || m_collection != 0
           || m_fitsProject;
}

void LibraryPanelModel::toggleTag(const QString& tag)
{
    if (m_tags.contains(tag)) {
        m_tags.removeAll(tag);
    } else {
        m_tags.removeAll(QString::fromStdString(oppositeTag(tag.toStdString())));
        m_tags << tag;
    }
    emit filterChanged();
    refilter();
}

void LibraryPanelModel::clearFilters()
{
    m_searchText.clear();
    m_genre.clear();
    m_kind.clear();
    m_tags.clear();
    m_collection = 0;
    m_fitsProject = false;
    emit filterChanged();
    refilter();
}

QVariantList LibraryPanelModel::genres() const
{
    QVariantList result;
    std::vector<std::string> seen;
    for (const MidiPattern& p : m_patterns) {
        if (!p.category.empty() && std::find(seen.begin(), seen.end(), p.category) == seen.end()) {
            seen.push_back(p.category);
        }
    }
    std::sort(seen.begin(), seen.end(), [](const std::string& a, const std::string& b) { return toLower(a) < toLower(b); });
    for (const std::string& g : seen) {
        result << QVariantMap { { "value", QString::fromStdString(g) }, { "title", QString::fromStdString(g) } };
    }
    return result;
}

QVariantList LibraryPanelModel::kinds() const
{
    std::vector<std::string> seen;
    for (const MidiPattern& p : m_patterns) {
        if (!p.kind.empty() && std::find(seen.begin(), seen.end(), p.kind) == seen.end()) {
            seen.push_back(p.kind);
        }
    }
    std::sort(seen.begin(), seen.end(), [](const std::string& a, const std::string& b) {
        return patternKindOrder(a) != patternKindOrder(b) ? patternKindOrder(a) < patternKindOrder(b) : toLower(a) < toLower(b);
    });
    QVariantList result;
    for (const std::string& k : seen) {
        result << QVariantMap { { "value", QString::fromStdString(k) }, { "title", kindTitle(k, true) } };
    }
    return result;
}

QVariantList LibraryPanelModel::tagPairs() const
{
    QVariantList result;
    for (const auto& [a, b] : tagPairList()) {
        result << QVariantMap {
            { "first", QString::fromStdString(a) }, { "firstTitle", tagTitle(a) },
            { "second", QString::fromStdString(b) }, { "secondTitle", tagTitle(b) },
        };
    }
    return result;
}

bool LibraryPanelModel::projectOpen() const
{
    return globalContext() && globalContext()->currentTrackeditProject() != nullptr;
}

au::trackedit::TrackId LibraryPanelModel::targetTrack() const
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project || !selectionController() || !trackNavigationController()) {
        return au::trackedit::INVALID_TRACK;
    }
    return chooseMonitoredTrack(trackNavigationController()->focusedTrack(), selectionController()->selectedTracks(),
                                [&project](au::trackedit::TrackId id) {
        const auto t = project->track(id);
        return t && t->type == au::trackedit::TrackType::Midi;
    });
}

void LibraryPanelModel::updateTarget()
{
    m_target = targetTrack();
    emit targetChanged();
}

QString LibraryPanelModel::targetTrackName() const
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project || m_target == au::trackedit::INVALID_TRACK) {
        return {};
    }
    const auto track = project->track(m_target);
    return track ? track->title.toQString() : QString();
}

const MidiPattern* LibraryPanelModel::patternAt(int row) const
{
    if (row < 0 || row >= static_cast<int>(m_rows.size())) {
        return nullptr;
    }
    return &m_patterns[m_rows[static_cast<size_t>(row)]];
}

void LibraryPanelModel::togglePreview(int row)
{
    const MidiPattern* pattern = patternAt(row);
    if (!pattern || !patternActions()) {
        return;
    }
    if (!m_previewing.empty() && m_previewing == pattern->path) {
        patternActions()->stopPreview();
        return;
    }
    patternActions()->startPreview(targetTrack(), *pattern);
}

void LibraryPanelModel::stopPreview()
{
    if (patternActions() && !m_previewing.empty()) {
        patternActions()->stopPreview();
    }
}

void LibraryPanelModel::addToTrack(int row)
{
    const MidiPattern* pattern = patternAt(row);
    if (!pattern || !patternActions() || !projectOpen()) {
        return;
    }
    const MidiPattern chosen = *pattern; // the rows can change while a track is added
    const std::string key = m_items[m_rows[static_cast<size_t>(row)]].key;
    au::trackedit::TrackId track = targetTrack();
    if (track == au::trackedit::INVALID_TRACK && dispatcher()) {
        // No MIDI track highlighted: make one (it becomes selected)
        dispatcher()->dispatch(MIDITRACK_NEW_MIDI_TRACK_COMMAND);
        track = targetTrack();
    }
    if (track == au::trackedit::INVALID_TRACK) {
        if (interactive()) {
            interactive()->error(muse::trc("projectscene", "Couldn't add the pattern"),
                                 muse::trc("projectscene", "Add a MIDI track first, then pick it."));
        }
        return;
    }
    patternActions()->stopPreview();
    const double at = playback() && playback()->player() ? playback()->player()->playbackPosition().raw() : 0.0;
    const muse::Ret ret = patternActions()->insertPattern(track, chosen, at);
    if (!ret) {
        if (interactive()) {
            interactive()->error(muse::trc("projectscene", "Couldn't add the pattern"), ret.text());
        }
        return;
    }
    if (favourites()) {
        favourites()->addRecent(key);
    }
    updateTarget();
}

void LibraryPanelModel::toggleFavourite(int row)
{
    if (row < 0 || row >= static_cast<int>(m_rows.size()) || !favourites()) {
        return;
    }
    const std::string& key = m_items[m_rows[static_cast<size_t>(row)]].key;
    favourites()->setFavourite(key, !favourites()->isFavourite(key));
}
