/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice input settings (ADR-0030)
*/
#include "voicesettingsmodel.h"

#include <algorithm>
#include <cmath>

#include "framework/global/translation.h"

using namespace au::projectscene;
using au::voicemidi::Correction;
using au::voicemidi::IVoiceMidi;

namespace {
constexpr double METER_FLOOR_DB = -70.0;
constexpr int DEFAULT_LOW = 24;   // C1
constexpr int DEFAULT_HIGH = 108; // C8
const char* const PITCH_NAMES[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

QVariantMap entry(const QString& text, const QVariant& value)
{
    return QVariantMap { { "text", text }, { "value", value } };
}

QString keyName(int tonic, bool minor)
{
    return minor
           //: Voice settings: a minor key; %1 is its tonic, e.g. "D"
           ? muse::qtrc("projectscene", "%1 minor").arg(PITCH_NAMES[tonic])
           //: Voice settings: a major key; %1 is its tonic, e.g. "D"
           : muse::qtrc("projectscene", "%1 major").arg(PITCH_NAMES[tonic]);
}
}

VoiceSettingsModel::VoiceSettingsModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    m_timer.setInterval(33);
    connect(&m_timer, &QTimer::timeout, this, &VoiceSettingsModel::liveChanged);
    if (voiceMidi()) {
        voiceMidi()->settingsChanged().onNotify(this, [this]() { emit settingsChanged(); });
        voiceMidi()->listeningChanged().onNotify(this, [this]() { emit liveChanged(); });
    }
}

// ---- settings

int VoiceSettingsModel::octaveShift() const
{
    return voiceMidi() ? voiceMidi()->octaveShift() : 0;
}

void VoiceSettingsModel::setOctaveShift(int octaves)
{
    if (voiceMidi() && octaves != octaveShift()) {
        voiceMidi()->setOctaveShift(octaves);
    }
}

double VoiceSettingsModel::thresholdDb() const
{
    return voiceMidi() ? voiceMidi()->thresholdDb() : -45.0;
}

void VoiceSettingsModel::setThresholdDb(double db)
{
    db = std::round(std::clamp(db, thresholdMinDb(), thresholdMaxDb()));
    if (voiceMidi() && db != thresholdDb()) {
        voiceMidi()->setThresholdDb(db);
    }
    emit settingsChanged(); // also when clamped, so the handle goes back in range
}

double VoiceSettingsModel::thresholdMinDb() const
{
    return IVoiceMidi::THRESHOLD_MIN_DB;
}

double VoiceSettingsModel::thresholdMaxDb() const
{
    return IVoiceMidi::THRESHOLD_MAX_DB;
}

double VoiceSettingsModel::meterFloorDb() const
{
    return METER_FLOOR_DB;
}

int VoiceSettingsModel::sensitivity() const
{
    return voiceMidi() ? static_cast<int>(std::lround(voiceMidi()->sensitivity() * 100.0)) : 50;
}

void VoiceSettingsModel::setSensitivity(int percent)
{
    if (voiceMidi() && percent != sensitivity()) {
        voiceMidi()->setSensitivity(std::clamp(percent, 0, 100) / 100.0);
    }
}

int VoiceSettingsModel::correction() const
{
    return voiceMidi() ? static_cast<int>(voiceMidi()->correction()) : 0;
}

void VoiceSettingsModel::setCorrection(int correction)
{
    if (voiceMidi() && correction != this->correction()) {
        voiceMidi()->setCorrection(static_cast<Correction>(std::clamp(correction, 0, 2)));
    }
}

QVariantList VoiceSettingsModel::correctionOptions() const
{
    return {
        //: Voice settings, key correction: every note can play
        entry(muse::qtrc("projectscene", "Off"), static_cast<int>(Correction::Off)),
        //: Voice settings, key correction: only the notes of a key and scale
        entry(muse::qtrc("projectscene", "Key"), static_cast<int>(Correction::Key)),
        //: Voice settings, key correction: only notes picked on a keyboard
        entry(muse::qtrc("projectscene", "Picked notes"), static_cast<int>(Correction::Notes)),
    };
}

bool VoiceSettingsModel::useSongKey() const
{
    return voiceMidi() ? voiceMidi()->useSongKey() : true;
}

void VoiceSettingsModel::setUseSongKey(bool use)
{
    if (voiceMidi() && use != useSongKey()) {
        voiceMidi()->setUseSongKey(use);
    }
}

QString VoiceSettingsModel::songKeyName() const
{
    if (!voiceMidi() || voiceMidi()->songKeyTonic() < 0) {
        //: Voice settings: the song has no key set, so C major is used
        return muse::qtrc("projectscene", "no key set: C major");
    }
    return keyName(voiceMidi()->songKeyTonic(), voiceMidi()->songKeyMinor());
}

int VoiceSettingsModel::keyTonic() const
{
    return voiceMidi() ? voiceMidi()->keyTonic() : 0;
}

void VoiceSettingsModel::setKeyTonic(int tonic)
{
    if (voiceMidi() && tonic != keyTonic()) {
        voiceMidi()->setKeyTonic(tonic);
    }
}

QVariantList VoiceSettingsModel::tonicOptions() const
{
    QVariantList options;
    for (int i = 0; i < 12; ++i) {
        options << entry(QString::fromLatin1(PITCH_NAMES[i]), i);
    }
    return options;
}

int VoiceSettingsModel::scale() const
{
    return voiceMidi() ? voiceMidi()->scale() : IVoiceMidi::SCALE_OF_KEY;
}

void VoiceSettingsModel::setScale(int scale)
{
    if (voiceMidi() && scale != this->scale()) {
        voiceMidi()->setScale(scale);
    }
}

QVariantList VoiceSettingsModel::scaleOptions() const
{
    // Values are voicemidi::ScaleKind
    return {
        //: Voice settings: scale that is major or minor, as the key is
        entry(muse::qtrc("projectscene", "Major or minor, as the key"), IVoiceMidi::SCALE_OF_KEY),
        entry(muse::qtrc("projectscene", "Major"), 0),
        entry(muse::qtrc("projectscene", "Minor"), 1),
        entry(muse::qtrc("projectscene", "Harmonic minor"), 2),
        entry(muse::qtrc("projectscene", "Major pentatonic"), 3),
        entry(muse::qtrc("projectscene", "Minor pentatonic"), 4),
        entry(muse::qtrc("projectscene", "Blues"), 5),
        entry(muse::qtrc("projectscene", "Dorian"), 6),
        entry(muse::qtrc("projectscene", "Mixolydian"), 7),
        //: Voice settings: scale with all twelve notes
        entry(muse::qtrc("projectscene", "Chromatic"), 8),
    };
}

int VoiceSettingsModel::pickedNotes() const
{
    return voiceMidi() ? voiceMidi()->pickedNotes() : 0;
}

int VoiceSettingsModel::allowedNotes() const
{
    return voiceMidi() ? voiceMidi()->allowedNotes() : 0xFFF;
}

int VoiceSettingsModel::lowNote() const
{
    return voiceMidi() ? voiceMidi()->lowNote() : DEFAULT_LOW;
}

int VoiceSettingsModel::highNote() const
{
    return voiceMidi() ? voiceMidi()->highNote() : DEFAULT_HIGH;
}

QString VoiceSettingsModel::correctionSummary() const
{
    if (!voiceMidi()) {
        return QString();
    }
    switch (voiceMidi()->correction()) {
    case Correction::Off:
        //: Voice settings popup: every note can play
        return muse::qtrc("projectscene", "Key correction: off");
    case Correction::Key: {
        QString key;
        if (voiceMidi()->useSongKey()) {
            key = songKeyName();
        } else {
            key = QString::fromLatin1(PITCH_NAMES[voiceMidi()->keyTonic()]);
        }
        const int s = voiceMidi()->scale();
        if (s != IVoiceMidi::SCALE_OF_KEY || !voiceMidi()->useSongKey()) {
            for (const QVariant& option : scaleOptions()) {
                const QVariantMap m = option.toMap();
                if (m.value("value").toInt() == s && s != IVoiceMidi::SCALE_OF_KEY) {
                    key += " · " + m.value("text").toString();
                }
            }
        }
        //: Voice settings popup: notes are moved into a key; %1 is the key, e.g. "D minor"
        return muse::qtrc("projectscene", "Key correction: %1").arg(key);
    }
    case Correction::Notes: {
        QStringList names;
        for (int i = 0; i < 12; ++i) {
            if ((voiceMidi()->pickedNotes() >> i) & 1) {
                names << QString::fromLatin1(PITCH_NAMES[i]);
            }
        }
        //: Voice settings popup: only these notes play; %1 lists them, e.g. "C, E, G"
        return muse::qtrc("projectscene", "Only: %1").arg(names.isEmpty() ? QStringLiteral("–") : names.join(", "));
    }
    }
    return QString();
}

bool VoiceSettingsModel::noteLimitEnabled() const
{
    return voiceMidi() ? voiceMidi()->noteLimitEnabled() : false;
}

void VoiceSettingsModel::setNoteLimitEnabled(bool enabled)
{
    if (voiceMidi() && enabled != noteLimitEnabled()) {
        voiceMidi()->setNoteLimitEnabled(enabled);
    }
}

int VoiceSettingsModel::noteLimitCount() const
{
    return voiceMidi() ? voiceMidi()->noteLimitCount() : 1;
}

void VoiceSettingsModel::setNoteLimitCount(int count)
{
    if (voiceMidi() && count != noteLimitCount()) {
        voiceMidi()->setNoteLimitCount(count);
    }
    emit settingsChanged(); // also when clamped
}

double VoiceSettingsModel::noteLimitSeconds() const
{
    return voiceMidi() ? voiceMidi()->noteLimitSeconds() : 1.0;
}

void VoiceSettingsModel::setNoteLimitSeconds(double seconds)
{
    seconds = std::round(seconds * 10.0) / 10.0;
    if (voiceMidi() && seconds != noteLimitSeconds()) {
        voiceMidi()->setNoteLimitSeconds(seconds);
    }
    emit settingsChanged(); // also when clamped
}

int VoiceSettingsModel::noteLimitMaxCount() const
{
    return IVoiceMidi::NOTE_LIMIT_MAX_COUNT;
}

double VoiceSettingsModel::noteLimitMinSeconds() const
{
    return IVoiceMidi::NOTE_LIMIT_MIN_SECONDS;
}

double VoiceSettingsModel::noteLimitMaxSeconds() const
{
    return IVoiceMidi::NOTE_LIMIT_MAX_SECONDS;
}

void VoiceSettingsModel::togglePickedNote(int pitchClass)
{
    if (!voiceMidi() || pitchClass < 0 || pitchClass >= 12) {
        return;
    }
    // From another mode: start from the notes allowed now, so a key can be adjusted note by note
    const int from = voiceMidi()->correction() == Correction::Notes ? voiceMidi()->pickedNotes() : voiceMidi()->allowedNotes();
    voiceMidi()->setPickedNotes(from ^ (1 << pitchClass));
    voiceMidi()->setCorrection(Correction::Notes);
}

void VoiceSettingsModel::setAllPickedNotes(bool all)
{
    if (voiceMidi()) {
        voiceMidi()->setPickedNotes(all ? 0xFFF : 0);
    }
}

void VoiceSettingsModel::setLowNote(int note)
{
    if (voiceMidi()) {
        note = std::clamp(note, 0, 127);
        voiceMidi()->setRange(note, std::max(note, highNote()));
    }
}

void VoiceSettingsModel::setHighNote(int note)
{
    if (voiceMidi()) {
        note = std::clamp(note, 0, 127);
        voiceMidi()->setRange(std::min(note, lowNote()), note);
    }
}

void VoiceSettingsModel::resetRange()
{
    if (voiceMidi()) {
        voiceMidi()->setRange(DEFAULT_LOW, DEFAULT_HIGH);
    }
}

// ---- live

double VoiceSettingsModel::meterPosition(double db)
{
    return std::clamp((db - METER_FLOOR_DB) / -METER_FLOOR_DB, 0.0, 1.0);
}

QString VoiceSettingsModel::nameOfNote(int note)
{
    if (note < 0 || note > 127) {
        return QString();
    }
    return QString("%1%2").arg(PITCH_NAMES[note % 12]).arg(note / 12 - 1);
}

QString VoiceSettingsModel::nameOf(int note) const
{
    return nameOfNote(note);
}

double VoiceSettingsModel::level() const
{
    return voiceMidi() && voiceMidi()->isListening() ? meterPosition(voiceMidi()->levelDb()) : 0.0;
}

QString VoiceSettingsModel::noteName() const
{
    return voiceMidi() ? nameOfNote(voiceMidi()->playingNote()) : QString();
}

int VoiceSettingsModel::playingNote() const
{
    return voiceMidi() ? voiceMidi()->playingNote() : -1;
}

double VoiceSettingsModel::heardPitch() const
{
    return voiceMidi() ? voiceMidi()->heardPitch() : 0.0;
}

QString VoiceSettingsModel::status() const
{
    if (!voiceMidi()) {
        return QString();
    }
    if (voiceMidi()->isListening()) {
        //: Voice input popup: the microphone being listened to; %1 is its name
        return muse::qtrc("projectscene", "Listening: %1").arg(QString::fromStdString(voiceMidi()->deviceName()));
    }
    if (!voiceMidi()->lastError().empty()) {
        //: Voice input popup: the microphone couldn't be used; %1 says why
        return muse::qtrc("projectscene", "Microphone unavailable: %1").arg(QString::fromStdString(voiceMidi()->lastError()));
    }
    //: Voice input popup: the voice is followed only while a MIDI track with the Voice input is highlighted
    return muse::qtrc("projectscene", "Select a MIDI track whose input is Voice to sing into it");
}

bool VoiceSettingsModel::active() const
{
    return m_timer.isActive();
}

void VoiceSettingsModel::setActive(bool active)
{
    if (active == m_timer.isActive()) {
        return;
    }
    if (active) {
        m_timer.start();
    } else {
        m_timer.stop();
    }
    emit activeChanged();
    emit liveChanged();
}

void VoiceSettingsModel::openWindow()
{
    if (!interactive()) {
        return;
    }
    const muse::Uri uri("audacity://projectscene/voicesettings");
    if (interactive()->isOpened(uri).val) {
        interactive()->raise(muse::UriQuery(uri));
        return;
    }
    interactive()->open(muse::UriQuery(uri));
}
