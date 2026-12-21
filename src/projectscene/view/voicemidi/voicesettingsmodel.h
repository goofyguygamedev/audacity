/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice input settings of a MIDI track (ADR-0030): the small popup next to the input
* dropdown (octave, threshold) and the Voice settings window (also sensitivity, key correction and
* range, with a live keyboard).
*/
#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/interactive/iinteractive.h"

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
    //! 0..100: how fast the voice is followed (0 = steady, 100 = quick)
    Q_PROPERTY(int sensitivity READ sensitivity WRITE setSensitivity NOTIFY settingsChanged)

    //! 0 off, 1 key, 2 picked notes
    Q_PROPERTY(int correction READ correction WRITE setCorrection NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList correctionOptions READ correctionOptions CONSTANT)
    Q_PROPERTY(bool useSongKey READ useSongKey WRITE setUseSongKey NOTIFY settingsChanged)
    //! "D minor", or that the song has no key
    Q_PROPERTY(QString songKeyName READ songKeyName NOTIFY settingsChanged)
    Q_PROPERTY(int keyTonic READ keyTonic WRITE setKeyTonic NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList tonicOptions READ tonicOptions CONSTANT)
    Q_PROPERTY(int scale READ scale WRITE setScale NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList scaleOptions READ scaleOptions CONSTANT)
    //! Pitch classes, bit 0 = C
    Q_PROPERTY(int pickedNotes READ pickedNotes NOTIFY settingsChanged)
    //! What the voice may play now (pitch classes, bit 0 = C)
    Q_PROPERTY(int allowedNotes READ allowedNotes NOTIFY settingsChanged)
    Q_PROPERTY(int lowNote READ lowNote NOTIFY settingsChanged)
    Q_PROPERTY(int highNote READ highNote NOTIFY settingsChanged)
    //! Advanced: at most noteLimitCount changes per noteLimitSeconds
    Q_PROPERTY(bool noteLimitEnabled READ noteLimitEnabled WRITE setNoteLimitEnabled NOTIFY settingsChanged)
    Q_PROPERTY(int noteLimitCount READ noteLimitCount WRITE setNoteLimitCount NOTIFY settingsChanged)
    Q_PROPERTY(double noteLimitSeconds READ noteLimitSeconds WRITE setNoteLimitSeconds NOTIFY settingsChanged)
    Q_PROPERTY(int noteLimitMaxCount READ noteLimitMaxCount CONSTANT)
    Q_PROPERTY(double noteLimitMinSeconds READ noteLimitMinSeconds CONSTANT)
    Q_PROPERTY(double noteLimitMaxSeconds READ noteLimitMaxSeconds CONSTANT)
    //! One line for the popup: "Key correction: D minor"
    Q_PROPERTY(QString correctionSummary READ correctionSummary NOTIFY settingsChanged)

    //! 0..1 on the meter (meterFloorDb..0 dBFS)
    Q_PROPERTY(double level READ level NOTIFY liveChanged)
    Q_PROPERTY(QString noteName READ noteName NOTIFY liveChanged)
    Q_PROPERTY(int playingNote READ playingNote NOTIFY liveChanged)
    //! The pitch heard now with cents (after the octave shift), 0 when none
    Q_PROPERTY(double heardPitch READ heardPitch NOTIFY liveChanged)
    Q_PROPERTY(QString status READ status NOTIFY liveChanged)
    //! Poll the live values (while a popup or the window is open)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

    muse::GlobalInject<voicemidi::IVoiceMidi> voiceMidi;
    muse::ContextInject<muse::IInteractive> interactive{ this };

public:
    explicit VoiceSettingsModel(QObject* parent = nullptr);

    int octaveShift() const;
    void setOctaveShift(int octaves);
    double thresholdDb() const;
    void setThresholdDb(double db);
    double thresholdMinDb() const;
    double thresholdMaxDb() const;
    double meterFloorDb() const;
    int sensitivity() const;
    void setSensitivity(int percent);

    int correction() const;
    void setCorrection(int correction);
    QVariantList correctionOptions() const;
    bool useSongKey() const;
    void setUseSongKey(bool use);
    QString songKeyName() const;
    int keyTonic() const;
    void setKeyTonic(int tonic);
    QVariantList tonicOptions() const;
    int scale() const;
    void setScale(int scale);
    QVariantList scaleOptions() const;
    int pickedNotes() const;
    int allowedNotes() const;
    int lowNote() const;
    int highNote() const;
    QString correctionSummary() const;
    bool noteLimitEnabled() const;
    void setNoteLimitEnabled(bool enabled);
    int noteLimitCount() const;
    void setNoteLimitCount(int count);
    double noteLimitSeconds() const;
    void setNoteLimitSeconds(double seconds);
    int noteLimitMaxCount() const;
    double noteLimitMinSeconds() const;
    double noteLimitMaxSeconds() const;

    double level() const;
    QString noteName() const;
    int playingNote() const;
    double heardPitch() const;
    QString status() const;
    bool active() const;
    void setActive(bool active);

    //! Add or remove a pitch class (0 = C) from the picked notes; from another mode, switches to
    //! picked notes starting from the notes allowed now
    Q_INVOKABLE void togglePickedNote(int pitchClass);
    //! Picked notes: every note, or none
    Q_INVOKABLE void setAllPickedNotes(bool all);
    //! Range (notes 0..127); the other end moves along when they would cross
    Q_INVOKABLE void setLowNote(int note);
    Q_INVOKABLE void setHighNote(int note);
    Q_INVOKABLE void resetRange();
    //! "C4", "F#3"… (middle C = C4)
    Q_INVOKABLE QString nameOf(int note) const;
    //! Open the Voice settings window
    Q_INVOKABLE void openWindow();

    //! 0..1 on the meter for a level in dBFS
    static double meterPosition(double db);
    static QString nameOfNote(int note);

signals:
    void settingsChanged();
    void liveChanged();
    void activeChanged();

private:
    QTimer m_timer;
};
}
