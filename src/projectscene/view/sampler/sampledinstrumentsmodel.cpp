/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "sampledinstrumentsmodel.h"

#include <algorithm>

#include <QDesktopServices>
#include <QFileInfo>
#include <QUrl>

#include "framework/global/translation.h"

#include "miditrack/miditrackcommands.h"
#include "miditrack/samplertypes.h"
#include "view/trackspanel/miditrackitem.h"

using namespace au::projectscene;
using namespace au::miditrack;

namespace {
QVariantMap entry(const QString& text, const QVariant& value)
{
    return QVariantMap { { "text", text }, { "value", value } };
}
}

SampledInstrumentsModel::SampledInstrumentsModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

void SampledInstrumentsModel::load()
{
    if (!midiLibrary()) {
        return;
    }
    m_instruments = midiLibrary()->sampledInstruments();
    m_customCategories = midiLibrary()->customSampleCategories();
    midiLibrary()->soundFontsChanged().onNotify(this, [this]() {
        m_instruments = midiLibrary()->sampledInstruments();
        m_customCategories = midiLibrary()->customSampleCategories();
        emit itemsChanged();
    }, muse::async::Asyncable::Mode::SetReplace);
    emit itemsChanged();
}

const SampledInstrument* SampledInstrumentsModel::at(int index) const
{
    return index >= 0 && index < static_cast<int>(m_instruments.size()) ? &m_instruments[static_cast<size_t>(index)] : nullptr;
}

int SampledInstrumentsModel::usedHere(const std::string& path) const
{
    const auto project = globalContext() ? globalContext()->currentTrackeditProject() : nullptr;
    if (!project || !midiTrackNotes() || !midiLibrary()) {
        return 0;
    }
    int count = 0;
    for (const trackedit::Track& track : project->trackList()) {
        if (track.type == trackedit::TrackType::Midi
            && midiLibrary()->resolveSoundFont(midiTrackNotes()->trackSound(track.id).soundFont) == path) {
            ++count;
        }
    }
    return count;
}

QVariantList SampledInstrumentsModel::items() const
{
    QVariantList result;
    for (const SampledInstrument& s : m_instruments) {
        const auto family = familyForSampleFolder(s.category);
        result << QVariantMap {
            { "name", QString::fromStdString(s.name) },
            { "category", QString::fromStdString(s.category) },
            { "categoryLabel", family ? instrumentFamilyName(*family) : QString::fromStdString(s.category) },
            { "path", QString::fromStdString(s.path) },
            { "editable", s.editable },
            { "usedHere", usedHere(s.path) },
        };
    }
    return result;
}

QVariantList SampledInstrumentsModel::categories() const
{
    QVariantList result;
    int index = 0;
    for (int f = 0; f < INSTRUMENT_FAMILY_COUNT; ++f) {
        result << entry(instrumentFamilyName(static_cast<InstrumentFamily>(f)), index++);
    }
    for (const std::string& c : m_customCategories) {
        //: A custom folder of sampled instruments in the category dropdown; %1 is its name
        result << entry(muse::qtrc("projectscene", "%1 (my folder)").arg(QString::fromStdString(c)), index++);
    }
    //: Category dropdown: make a new folder for the instrument
    result << entry(muse::qtrc("projectscene", "New folder…"), index++);
    return result;
}

int SampledInstrumentsModel::indexOfPath(const QString& path) const
{
    for (size_t i = 0; i < m_instruments.size(); ++i) {
        if (QString::fromStdString(m_instruments[i].path).compare(path, Qt::CaseInsensitive) == 0) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int SampledInstrumentsModel::categoryIndexOf(int index) const
{
    const SampledInstrument* s = at(index);
    if (!s) {
        return 0;
    }
    if (const auto family = familyForSampleFolder(s->category)) {
        return static_cast<int>(*family);
    }
    const auto it = std::find(m_customCategories.begin(), m_customCategories.end(), s->category);
    return INSTRUMENT_FAMILY_COUNT + static_cast<int>(it - m_customCategories.begin());
}

bool SampledInstrumentsModel::isNewCategory(int categoryIndex) const
{
    return categoryIndex >= INSTRUMENT_FAMILY_COUNT + static_cast<int>(m_customCategories.size());
}

QString SampledInstrumentsModel::apply(int index, const QString& name, int categoryIndex, const QString& newFolderName)
{
    const SampledInstrument* s = at(index);
    if (!s || !midiLibrary()) {
        return {};
    }
    std::string category;
    if (categoryIndex < INSTRUMENT_FAMILY_COUNT) {
        category = sampleCategoryFolders()[static_cast<size_t>(std::max(0, categoryIndex))];
    } else if (!isNewCategory(categoryIndex)) {
        category = m_customCategories[static_cast<size_t>(categoryIndex - INSTRUMENT_FAMILY_COUNT)];
    } else if (newFolderName.trimmed().isEmpty()) {
        setError(muse::qtrc("projectscene", "Type a name for the new folder."));
        return {};
    } else {
        category = newFolderName.trimmed().toStdString();
    }
    if (name.trimmed().isEmpty()) {
        setError(muse::qtrc("projectscene", "Type a name for the instrument."));
        return {};
    }
    const muse::RetVal<std::string> moved = midiLibrary()->moveSampledInstrument(s->path, category, name.trimmed().toStdString());
    if (!moved.ret) {
        setError(QString::fromStdString(moved.ret.text()));
        return {};
    }
    setError({});
    return QString::fromStdString(moved.val);
}

void SampledInstrumentsModel::remove(int index)
{
    const SampledInstrument* s = at(index);
    if (!s || !interactive()) {
        return;
    }
    const std::string path = s->path;
    const int used = usedHere(path);
    //: Asked before deleting a sampled instrument; %1 is its name
    const std::string title = muse::qtrc("projectscene", "Delete “%1”?").arg(QString::fromStdString(s->name)).toStdString();
    std::string text = muse::trc("projectscene", "The instrument and the audio it was made from are deleted from your computer. "
                                                 "Tracks that use it, in any project, become silent until you pick another instrument.");
    if (used > 0) {
        //: Before deleting a sampled instrument: how many tracks of the open project use it
        text += "\n\n" + muse::qtrc("projectscene", "%n track(s) in this project use it.", nullptr, used).toStdString();
    }
    auto promise = interactive()->warning(title, text,
                                          { interactive()->buttonData(muse::IInteractive::Button::Cancel),
                                            muse::IInteractive::ButtonData(int(muse::IInteractive::Button::CustomButton) + 1,
                                                                           muse::trc("projectscene", "Delete"), true) },
                                          int(muse::IInteractive::Button::Cancel), { muse::IInteractive::Option::WithIcon },
                                          muse::trc("projectscene", "Sampled instruments"));
    promise.onResolve(this, [this, path](const muse::IInteractive::Result& res) {
        if (res.button() != int(muse::IInteractive::Button::CustomButton) + 1 || !midiLibrary()) {
            return;
        }
        const muse::Ret ret = midiLibrary()->deleteSampledInstrument(path);
        setError(ret ? QString() : QString::fromStdString(ret.text()));
    });
}

void SampledInstrumentsModel::edit(int index)
{
    const SampledInstrument* s = at(index);
    if (!s || !interactive()) {
        return;
    }
    muse::UriQuery query { muse::Uri(MIDITRACK_SAMPLE_TO_INSTRUMENT_URI) };
    query.addParam("editPath", muse::Val(s->path));
    interactive()->open(query);
}

void SampledInstrumentsModel::showInFolder(int index)
{
    if (const SampledInstrument* s = at(index)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(QString::fromStdString(s->path)).absolutePath()));
    }
}

QString SampledInstrumentsModel::errorText() const
{
    return m_error;
}

void SampledInstrumentsModel::setError(const QString& text)
{
    if (text != m_error) {
        m_error = text;
        emit errorTextChanged();
    }
}
