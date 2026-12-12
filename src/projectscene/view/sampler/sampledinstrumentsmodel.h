/*
* Audacity: A Digital Audio Editor
*
* daw/main: model of the "Sampled instruments" dialog (MIDI track instrument picker > "Manage sampled
* instruments…"): lists the instruments made from audio, and renames, moves, edits or deletes them.
*/
#pragma once

#include <QObject>
#include <QVariantList>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/interactive/iinteractive.h"

#include "context/iglobalcontext.h"
#include "miditrack/imidilibrary.h"
#include "miditrack/imiditracknotes.h"

namespace au::projectscene {
class SampledInstrumentsModel : public QObject, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    muse::GlobalInject<miditrack::IMidiLibrary> midiLibrary;
    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<miditrack::IMidiTrackNotes> midiTrackNotes{ this };
    muse::ContextInject<muse::IInteractive> interactive{ this };

    //! [{name, category (folder), categoryLabel, path, editable, usedHere (tracks in this project)}],
    //! sorted by category then name
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    //! [{text, value}]: the premade categories, then the custom folders, then "New folder…"
    Q_PROPERTY(QVariantList categories READ categories NOTIFY itemsChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)

public:
    explicit SampledInstrumentsModel(QObject* parent = nullptr);

    Q_INVOKABLE void load();
    //! The index of the instrument at `path` in items, or -1
    Q_INVOKABLE int indexOfPath(const QString& path) const;
    //! The categories entry of an item's folder
    Q_INVOKABLE int categoryIndexOf(int index) const;
    Q_INVOKABLE bool isNewCategory(int categoryIndex) const;
    //! Renames and/or moves the instrument. @return its new path ("" if it failed)
    Q_INVOKABLE QString apply(int index, const QString& name, int categoryIndex, const QString& newFolderName);
    //! Asks, then deletes
    Q_INVOKABLE void remove(int index);
    //! Opens the sampler on the instrument's saved source
    Q_INVOKABLE void edit(int index);
    Q_INVOKABLE void showInFolder(int index);

    QVariantList items() const;
    QVariantList categories() const;
    QString errorText() const;

signals:
    void itemsChanged();
    void errorTextChanged();

private:
    void setError(const QString& text);
    int usedHere(const std::string& path) const;
    const miditrack::SampledInstrument* at(int index) const;

    std::vector<miditrack::SampledInstrument> m_instruments;
    std::vector<std::string> m_customCategories;
    QString m_error;
};
}
