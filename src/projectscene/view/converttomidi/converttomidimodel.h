/*
* Audacity: A Digital Audio Editor
*
* daw/main: model of the "Convert to MIDI" dialog (audio track and clip menus): which part of the
* track to listen to, what it holds and how to time the notes (ADR-0029)
*/
#pragma once

#include <QObject>
#include <QVariantList>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "miditrack/isampleinstruments.h"
#include "songtomidi/iaudiotomidi.h"

namespace au::projectscene {
class ConvertToMidiModel : public QObject, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    muse::ContextInject<miditrack::ISampleInstruments> sampleInstruments{ this }; // the track's name, extent and waveform
    muse::ContextInject<songtomidi::IAudioToMidi> audioToMidi{ this };

    Q_PROPERTY(QString trackName READ trackName NOTIFY loaded)
    Q_PROPERTY(double viewStart READ viewStart NOTIFY loaded)
    Q_PROPERTY(double viewEnd READ viewEnd NOTIFY loaded)
    Q_PROPERTY(QVariantList peaks READ peaks NOTIFY loaded)
    //! [{text, value}]: "This clip", "Selection", "Whole track", "Custom"
    Q_PROPERTY(QVariantList sourceOptions READ sourceOptions NOTIFY loaded)

    Q_PROPERTY(int source READ source WRITE setSource NOTIFY rangeChanged)
    Q_PROPERTY(double rangeStart READ rangeStart WRITE setRangeStart NOTIFY rangeChanged)
    Q_PROPERTY(double rangeEnd READ rangeEnd WRITE setRangeEnd NOTIFY rangeChanged)
    Q_PROPERTY(int maxMinutes READ maxMinutes CONSTANT)

    Q_PROPERTY(QVariantList partOptions READ partOptions CONSTANT)
    Q_PROPERTY(int part READ part WRITE setPart NOTIFY settingsChanged)
    Q_PROPERTY(QString partHint READ partHint NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList timingOptions READ timingOptions CONSTANT)
    Q_PROPERTY(int timing READ timing WRITE setTiming NOTIFY settingsChanged)
    Q_PROPERTY(QString timingHint READ timingHint NOTIFY settingsChanged)
    Q_PROPERTY(bool detectTempo READ detectTempo WRITE setDetectTempo NOTIFY settingsChanged)
    Q_PROPERTY(double tempo READ tempo WRITE setTempo NOTIFY settingsChanged)
    Q_PROPERTY(int sensitivity READ sensitivity WRITE setSensitivity NOTIFY settingsChanged) //!< 0..100

    Q_PROPERTY(bool canConvert READ canConvert NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)

public:
    explicit ConvertToMidiModel(QObject* parent = nullptr);
    ~ConvertToMidiModel() override;

    //! From a clip's menu, `clipStart`/`clipEnd` are its range (else negative)
    Q_INVOKABLE void load(int trackId, double clipStart = -1.0, double clipEnd = -1.0);
    Q_INVOKABLE void convert();
    Q_INVOKABLE void cancel();
    //! (min, max) pairs over [start, end), for the zoomed waveform
    Q_INVOKABLE QVariantList peaksFor(double start, double end, int buckets) const;

    QString trackName() const;
    double viewStart() const;
    double viewEnd() const;
    QVariantList peaks() const;
    QVariantList sourceOptions() const;

    int source() const;
    void setSource(int source);
    double rangeStart() const;
    void setRangeStart(double t);
    double rangeEnd() const;
    void setRangeEnd(double t);
    int maxMinutes() const;

    QVariantList partOptions() const;
    int part() const;
    void setPart(int part);
    QString partHint() const;
    QVariantList timingOptions() const;
    int timing() const;
    void setTiming(int timing);
    QString timingHint() const;
    bool detectTempo() const;
    void setDetectTempo(bool on);
    double tempo() const;
    void setTempo(double tempo);
    int sensitivity() const;
    void setSensitivity(int percent);

    bool canConvert() const;
    bool running() const;
    double progress() const;
    QString errorText() const;

signals:
    void loaded();
    void rangeChanged();
    void settingsChanged();
    void stateChanged();
    void progressChanged();
    //! The MIDI track was added: close the dialog
    void converted();

private:
    enum Source { FromClip = 0, FromSelection, WholeTrack, Custom };

    void setRange(double start, double end, int source);
    bool hasClip() const;

    trackedit::TrackId m_trackId = trackedit::INVALID_TRACK;
    miditrack::SampleSourceInfo m_info;
    QVariantList m_peaks;
    double m_viewStart = 0.0;
    double m_viewEnd = 0.0;
    double m_clipStart = -1.0;
    double m_clipEnd = -1.0;

    int m_source = WholeTrack;
    double m_start = 0.0;
    double m_end = 0.0;

    songtomidi::TranscribeSettings m_settings;
    bool m_detectTempo = true;
    double m_tempo = 120.0;

    bool m_running = false;
    double m_progress = 0.0;
    QString m_error;
};
}
