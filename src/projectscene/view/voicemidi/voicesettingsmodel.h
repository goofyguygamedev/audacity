/*
* Audacity: A Digital Audio Editor
*
* daw/main: the small Voice settings popup of a MIDI track (ADR-0030): octave, sensitivity with a
* live level meter, and the note heard right now.
*/
#pragma once

#include <QObject>
#include <QTimer>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "voicemidi/ivoicemidi.h"

namespace au::projectscene {
class VoiceSettingsModel : public QObject, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    Q_PROPERTY(int octaveShift READ octaveShift WRITE setOctaveShift NOTIFY settingsChanged)
    //! dBFS a sound must pass to play notes (whole dB)
    Q_PROPERTY(double thresholdDb READ thresholdDb WRITE setThresholdDb NOTIFY settingsChanged)
    Q_PROPERTY(double thresholdMinDb READ thresholdMinDb CONSTANT)
    Q_PROPERTY(double thresholdMaxDb READ thresholdMaxDb CONSTANT)
    //! The meter's range, dBFS: the threshold slider spans the same range
    Q_PROPERTY(double meterFloorDb READ meterFloorDb CONSTANT)
    //! 0..1 on the meter (meterFloorDb..0 dBFS)
    Q_PROPERTY(double level READ level NOTIFY liveChanged)
    Q_PROPERTY(QString noteName READ noteName NOTIFY liveChanged)
    Q_PROPERTY(QString status READ status NOTIFY liveChanged)
    //! Poll the live values (while the popup is open)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

    muse::GlobalInject<voicemidi::IVoiceMidi> voiceMidi;

public:
    explicit VoiceSettingsModel(QObject* parent = nullptr);

    int octaveShift() const;
    void setOctaveShift(int octaves);
    double thresholdDb() const;
    void setThresholdDb(double db);
    double thresholdMinDb() const;
    double thresholdMaxDb() const;
    double meterFloorDb() const;
    double level() const;
    QString noteName() const;
    QString status() const;
    bool active() const;
    void setActive(bool active);

    //! 0..1 on the meter for a level in dBFS
    static double meterPosition(double db);
    //! "C4", "F#3"… (middle C = C4)
    static QString nameOfNote(int note);

signals:
    void settingsChanged();
    void liveChanged();
    void activeChanged();

private:
    QTimer m_timer;
};
}
