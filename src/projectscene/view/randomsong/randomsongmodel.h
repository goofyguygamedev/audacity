/*
* Audacity: A Digital Audio Editor
*
* daw/main: the "Create random song" panel: options, a live blueprint of the song they make, and
* buttons to make it (ADR-0023)
*/
#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "songgen/isonggenerator.h"

namespace au::projectscene {
class RandomSongModel : public QObject, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    // Choices for the dropdowns: [{text, value}]
    Q_PROPERTY(QVariantList genreOptions READ genreOptions NOTIFY genresChanged)
    Q_PROPERTY(QVariantList blendOptions READ blendOptions NOTIFY genresChanged)
    Q_PROPERTY(QVariantList moodOptions READ moodOptions CONSTANT)
    Q_PROPERTY(QVariantList formOptions READ formOptions CONSTANT)
    Q_PROPERTY(QVariantList lengthOptions READ lengthOptions CONSTANT)
    Q_PROPERTY(QVariantList soundOptions READ soundOptions CONSTANT)
    Q_PROPERTY(QVariantList keyOptions READ keyOptions CONSTANT)
    Q_PROPERTY(QVariantList trackCountOptions READ trackCountOptions CONSTANT)
    Q_PROPERTY(QVariantList partOptions READ partOptions CONSTANT)

    // The options
    Q_PROPERTY(QString genre READ genre WRITE setGenre NOTIFY optionsChanged)
    Q_PROPERTY(QString blendGenre READ blendGenre WRITE setBlendGenre NOTIFY optionsChanged)
    Q_PROPERTY(int mood READ mood WRITE setMood NOTIFY optionsChanged)
    Q_PROPERTY(int form READ form WRITE setForm NOTIFY optionsChanged)
    Q_PROPERTY(int length READ length WRITE setLength NOTIFY optionsChanged)
    Q_PROPERTY(int sounds READ sounds WRITE setSounds NOTIFY optionsChanged)
    //! -2 pick one, -1 the project's key, 0..11 major tonic, 12..23 minor tonic
    Q_PROPERTY(int key READ key WRITE setKey NOTIFY optionsChanged)
    Q_PROPERTY(int tempo READ tempo WRITE setTempo NOTIFY optionsChanged) //!< 0 = the genre's
    Q_PROPERTY(int trackCount READ trackCount WRITE setTrackCount NOTIFY optionsChanged)
    Q_PROPERTY(int parts READ parts WRITE setParts NOTIFY optionsChanged)
    Q_PROPERTY(bool humanize READ humanize WRITE setHumanize NOTIFY optionsChanged)
    Q_PROPERTY(bool fades READ fades WRITE setFades NOTIFY optionsChanged)
    Q_PROPERTY(bool sectionLabels READ sectionLabels WRITE setSectionLabels NOTIFY optionsChanged)
    Q_PROPERTY(bool useProjectMusic READ useProjectMusic WRITE setUseProjectMusic NOTIFY optionsChanged)
    Q_PROPERTY(bool startAtPlayPosition READ startAtPlayPosition WRITE setStartAtPlayPosition NOTIFY optionsChanged)
    Q_PROPERTY(int seed READ seed WRITE setSeed NOTIFY optionsChanged)
    Q_PROPERTY(bool replaceLast READ replaceLast WRITE setReplaceLast NOTIFY optionsChanged)

    Q_PROPERTY(bool canReplaceLast READ canReplaceLast NOTIFY lastChanged)
    Q_PROPERTY(QString lastTitle READ lastTitle NOTIFY lastChanged)
    Q_PROPERTY(QString projectSummary READ projectSummary NOTIFY lastChanged)

    // The plan
    Q_PROPERTY(bool planOk READ planOk NOTIFY planChanged)
    Q_PROPERTY(QString planError READ planError NOTIFY planChanged)
    Q_PROPERTY(QString title READ title NOTIFY planChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY planChanged)
    Q_PROPERTY(QString details READ details NOTIFY planChanged)
    Q_PROPERTY(QVariantList sections READ sections NOTIFY planChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY planChanged)
    Q_PROPERTY(int totalBars READ totalBars NOTIFY planChanged)

    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

    muse::ContextInject<songgen::ISongGenerator> songGenerator{ this };

public:
    explicit RandomSongModel(QObject* parent = nullptr);

    Q_INVOKABLE void load();
    //! A new seed: same options, another song
    Q_INVOKABLE void reroll();
    //! Every option at random (and a new seed); nothing is made yet
    Q_INVOKABLE void surprise();
    Q_INVOKABLE void resetOptions();
    Q_INVOKABLE void togglePart(int part);
    //! Makes the song shown; then rolls a new seed for the next one
    Q_INVOKABLE bool create();
    //! Everything at random, made at once (the panel's options aren't touched)
    Q_INVOKABLE bool trueRandom();

    QVariantList genreOptions() const;
    QVariantList blendOptions() const;
    QVariantList moodOptions() const;
    QVariantList formOptions() const;
    QVariantList lengthOptions() const;
    QVariantList soundOptions() const;
    QVariantList keyOptions() const;
    QVariantList trackCountOptions() const;
    QVariantList partOptions() const;

    QString genre() const;
    void setGenre(const QString& v);
    QString blendGenre() const;
    void setBlendGenre(const QString& v);
    int mood() const;
    void setMood(int v);
    int form() const;
    void setForm(int v);
    int length() const;
    void setLength(int v);
    int sounds() const;
    void setSounds(int v);
    int key() const;
    void setKey(int v);
    int tempo() const;
    void setTempo(int v);
    int trackCount() const;
    void setTrackCount(int v);
    int parts() const;
    void setParts(int v);
    bool humanize() const;
    void setHumanize(bool v);
    bool fades() const;
    void setFades(bool v);
    bool sectionLabels() const;
    void setSectionLabels(bool v);
    bool useProjectMusic() const;
    void setUseProjectMusic(bool v);
    bool startAtPlayPosition() const;
    void setStartAtPlayPosition(bool v);
    int seed() const;
    void setSeed(int v);
    bool replaceLast() const;
    void setReplaceLast(bool v);

    bool canReplaceLast() const;
    QString lastTitle() const;
    QString projectSummary() const;

    bool planOk() const;
    QString planError() const;
    QString title() const;
    QString summary() const;
    QString details() const;
    QVariantList sections() const;
    QVariantList tracks() const;
    int totalBars() const;
    QString status() const;

signals:
    void genresChanged();
    void optionsChanged();
    void lastChanged();
    void planChanged();
    void statusChanged();

private:
    template<typename T>
    void change(T& field, const T& value);
    void schedulePlan();
    void replan();
    void setStatus(const QString& status);

    songgen::SongOptions m_options;
    songgen::SongPlan m_plan;
    std::vector<std::string> m_genres;
    bool m_replaceLast = true;
    QString m_status;
    QTimer m_planTimer;
};
}
