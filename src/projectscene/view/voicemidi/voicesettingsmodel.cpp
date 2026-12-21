/*
* Audacity: A Digital Audio Editor
*
* daw/main: the Voice settings popup (ADR-0030)
*/
#include "voicesettingsmodel.h"

#include <algorithm>
#include <cmath>

#include "framework/global/translation.h"

using namespace au::projectscene;

namespace {
constexpr double METER_FLOOR_DB = -70.0;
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
    return voicemidi::IVoiceMidi::THRESHOLD_MIN_DB;
}

double VoiceSettingsModel::thresholdMaxDb() const
{
    return voicemidi::IVoiceMidi::THRESHOLD_MAX_DB;
}

double VoiceSettingsModel::meterFloorDb() const
{
    return METER_FLOOR_DB;
}

double VoiceSettingsModel::meterPosition(double db)
{
    return std::clamp((db - METER_FLOOR_DB) / -METER_FLOOR_DB, 0.0, 1.0);
}

QString VoiceSettingsModel::nameOfNote(int note)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (note < 0 || note > 127) {
        return QString();
    }
    return QString("%1%2").arg(names[note % 12]).arg(note / 12 - 1);
}

double VoiceSettingsModel::level() const
{
    return voiceMidi() && voiceMidi()->isListening() ? meterPosition(voiceMidi()->levelDb()) : 0.0;
}

QString VoiceSettingsModel::noteName() const
{
    return voiceMidi() ? nameOfNote(voiceMidi()->playingNote()) : QString();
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
    //: Voice input popup: the voice is followed only while this MIDI track is highlighted
    return muse::qtrc("projectscene", "Select this track to sing into it");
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
