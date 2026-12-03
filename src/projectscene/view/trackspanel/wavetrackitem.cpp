/*
* Audacity: A Digital Audio Editor
*/

#include "wavetrackitem.h"

#include <algorithm>

#include <QMetaType>
#include <QVariantMap>
#include <QString>

#include "translation.h"
#include "playback/playbacktypes.h"
#include "projectscene/iprojectviewstate.h"
#include "project/iaudacityproject.h"
#include "playback/iaudiooutput.h"

using namespace au::projectscene;
using namespace au::trackedit;
using namespace au::audio;

static constexpr float PAN_SCALING_FACTOR = 100.f;
static constexpr float MIN_ALLOWED_PRESSURE = -145.f;
static constexpr float MAX_ALLOWED_PRESSURE = 0.f;

WaveTrackItem::WaveTrackItem(QObject* parent)
    : TrackItem(parent),
    m_leftChannelPressure(playback::MIN_DISPLAYED_DBFS),
    m_rightChannelPressure(playback::MIN_DISPLAYED_DBFS)
{
    connect(this, &WaveTrackItem::mutedChanged, this, [this]() {
        if (muted()) {
            resetAudioChannelsVolumePressure();
        }
    });
}

void WaveTrackItem::init(const trackedit::Track& track)
{
    TrackItem::init(track);

    emit channelCountChanged();

    playback()->audioOutput()->playbackTrackSignalChanges(trackId())
    .onReceive(this, [this](audio::audioch_t channel, const au::audio::MeterSignal& meterSignal) {
        showSignal(m_playbackLevels, channel, meterSignal);
    }, muse::async::Asyncable::Mode::SetReplace);

    record()->audioInput()->recordTrackSignalChanges(trackId())
    .onReceive(this, [this](audio::audioch_t channel, const au::audio::MeterSignal& meterSignal) {
        showSignal(m_inputLevels, channel, meterSignal);
    }, muse::async::Asyncable::Mode::SetReplace);

    const auto ctrl = trackPlaybackControl();
    m_outParams.volume = ctrl->volume(trackId());
    m_outParams.pan = ctrl->pan(trackId());
    m_outParams.solo = ctrl->solo(trackId());
    m_outParams.muted = ctrl->muted(trackId());
    emit volumeLevelChanged(m_outParams.volume);
    emit panChanged(m_outParams.pan);
    emit soloChanged();
    emit mutedChanged();
    emit outputParamsChanged(m_outParams);

    // daw/main: record arm and input source
    if (trackInputs()) {
        trackInputs()->trackInputChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == this->trackId()) {
                fitHeightToInputSource();
                emit trackInputChanged();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
        trackInputs()->devicesChanged().onNotify(this, [this]() {
            emit trackInputChanged();
        }, muse::async::Asyncable::Mode::SetReplace);
        fitHeightToInputSource();
        emit trackInputChanged();
    }

    // daw/main: key lock
    if (midiTrackNotes()) {
        midiTrackNotes()->trackLocksChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == this->trackId()) {
                emit keyLockedChanged();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
        emit keyLockedChanged();
    }

    ctrl->muteOrSoloChanged().onReceive(this, [this](long trackId) {
        if (trackId != this->trackId()) {
            return;
        }
        muteOrSoloChanged();
    }, muse::async::Asyncable::Mode::SetReplace);
}

void WaveTrackItem::muteOrSoloChanged()
{
    auto paramChanged = false;
    if (m_outParams.solo != trackPlaybackControl()->solo(trackId())) {
        m_outParams.solo = !m_outParams.solo;
        paramChanged = true;
        emit soloChanged();
    }
    if (m_outParams.muted != trackPlaybackControl()->muted(trackId())) {
        m_outParams.muted = !m_outParams.muted;
        paramChanged = true;
        emit mutedChanged();
    }
    if (paramChanged) {
        emit outputParamsChanged(m_outParams);
    }
}

bool WaveTrackItem::outputOnly() const
{
    return m_outputOnly;
}

int WaveTrackItem::channelCount() const
{
    switch (trackType()) {
    case trackedit::TrackType::Mono:
        return 1;
    case trackedit::TrackType::Stereo:
        return 2;
    default:
        return 0;
    }
}

float WaveTrackItem::leftChannelPressure() const
{
    return m_leftChannelPressure;
}

float WaveTrackItem::rightChannelPressure() const
{
    return m_rightChannelPressure;
}

float WaveTrackItem::leftChannelRMS() const
{
    return m_leftChannelRMS;
}

float WaveTrackItem::rightChannelRMS() const
{
    return m_rightChannelRMS;
}

float WaveTrackItem::volumeLevel() const
{
    return m_outParams.volume;
}

int WaveTrackItem::pan() const
{
    return m_outParams.pan * PAN_SCALING_FACTOR;
}

bool WaveTrackItem::solo() const
{
    return m_outParams.solo;
}

bool WaveTrackItem::muted() const
{
    return m_outParams.muted;
}

void WaveTrackItem::loadOutputParams(const audio::AudioOutputParams& newParams)
{
    if (!muse::RealIsEqual(m_outParams.volume, newParams.volume)) {
        m_outParams.volume = newParams.volume;
        emit volumeLevelChanged(newParams.volume);
    }

    if (!muse::RealIsEqual(m_outParams.pan, newParams.pan)) {
        m_outParams.pan = newParams.pan;
        emit panChanged(newParams.pan);
    }

    if (m_outParams.solo != newParams.solo) {
        m_outParams.solo = newParams.solo;
        emit soloChanged();
    }

    if (m_outParams.muted != newParams.muted) {
        m_outParams.muted = newParams.muted;
        emit mutedChanged();
    }
}

void WaveTrackItem::setLeftChannelPressure(float leftChannelPressure)
{
    if (qFuzzyCompare(m_leftChannelPressure, leftChannelPressure)) {
        return;
    }

    m_leftChannelPressure = leftChannelPressure;
    emit leftChannelPressureChanged(m_leftChannelPressure);
}

void WaveTrackItem::setRightChannelPressure(float rightChannelPressure)
{
    if (qFuzzyCompare(m_rightChannelPressure, rightChannelPressure)) {
        return;
    }

    m_rightChannelPressure = rightChannelPressure;
    emit rightChannelPressureChanged(m_rightChannelPressure);
}

void WaveTrackItem::setLeftChannelRMS(float leftChannelRMS)
{
    if (qFuzzyCompare(m_leftChannelRMS, leftChannelRMS)) {
        return;
    }

    m_leftChannelRMS = leftChannelRMS;
    emit leftChannelRMSChanged(m_leftChannelRMS);
}

void WaveTrackItem::setRightChannelRMS(float rightChannelRMS)
{
    if (qFuzzyCompare(m_rightChannelRMS, rightChannelRMS)) {
        return;
    }

    m_rightChannelRMS = rightChannelRMS;
    emit rightChannelRMSChanged(m_rightChannelRMS);
}

void WaveTrackItem::setVolumeLevel(float volumeLevel, bool completed)
{
    trackPlaybackControl()->setVolume(trackId(), volumeLevel, completed);

    if (m_outParams.volume == volumeLevel) {
        return;
    }
    m_outParams.volume = volumeLevel;
    emit volumeLevelChanged(m_outParams.volume);
    emit outputParamsChanged(m_outParams);
}

void WaveTrackItem::setPan(int pan, bool completed)
{
    const float scaled = pan / PAN_SCALING_FACTOR;
    trackPlaybackControl()->setPan(trackId(), scaled, completed);

    if (m_outParams.pan == scaled) {
        return;
    }
    m_outParams.pan = scaled;
    emit panChanged(pan);
    emit outputParamsChanged(m_outParams);
}

void WaveTrackItem::setSolo(bool solo)
{
    const bool exclusive = application()->keyboardModifiers().testFlag(Qt::ShiftModifier);
    trackPlaybackControl()->setSolo(trackId(), solo, exclusive);
}

void WaveTrackItem::setMuted(bool mute)
{
    const bool exclusive = application()->keyboardModifiers().testFlag(Qt::ShiftModifier);
    trackPlaybackControl()->setMuted(trackId(), mute, exclusive);
}

void WaveTrackItem::setAudioChannelVolumePressure(const trackedit::audioch_t chNum, const float newValue)
{
    float clampedValue = std::clamp(newValue, MIN_ALLOWED_PRESSURE, MAX_ALLOWED_PRESSURE);
    chNum == 0 ? setLeftChannelPressure(clampedValue) : setRightChannelPressure(clampedValue);
}

void WaveTrackItem::setAudioChannelRMS(const trackedit::audioch_t chNum, const float newValue)
{
    float clampedValue = std::clamp(newValue, MIN_ALLOWED_PRESSURE, MAX_ALLOWED_PRESSURE);
    chNum == 0 ? setLeftChannelRMS(clampedValue) : setRightChannelRMS(clampedValue);
}

void WaveTrackItem::showSignal(TrackLevels& levels, const trackedit::audioch_t chNum, const audio::MeterSignal& meterSignal)
{
    if (chNum >= levels.size()) {
        return;
    }

    levels[chNum] = { meterSignal.peak.pressure, meterSignal.rms.pressure };
    setAudioChannelVolumePressure(chNum, std::max(m_playbackLevels[chNum].pressure, m_inputLevels[chNum].pressure));
    setAudioChannelRMS(chNum, std::max(m_playbackLevels[chNum].rms, m_inputLevels[chNum].rms));
}

void WaveTrackItem::resetAudioChannelsVolumePressure()
{
    m_playbackLevels = {};
    m_inputLevels = {};
    setLeftChannelPressure(playback::MIN_DISPLAYED_DBFS);
    setRightChannelPressure(playback::MIN_DISPLAYED_DBFS);
    setLeftChannelRMS(playback::MIN_DISPLAYED_DBFS);
    setRightChannelRMS(playback::MIN_DISPLAYED_DBFS);
}

const AudioOutputParams& WaveTrackItem::outputParams() const
{
    return m_outParams;
}

bool WaveTrackItem::isAudible() const
{
    return trackType() != TrackType::Label;
}

// daw/main: record arm and input source
bool WaveTrackItem::armed() const
{
    return trackInputs() && trackInputs()->isArmed(trackId());
}

void WaveTrackItem::setArmed(bool armed)
{
    if (trackInputs()) {
        trackInputs()->setArmed(trackId(), armed);
    }
}

int WaveTrackItem::inputKind() const
{
    return trackInputs() ? static_cast<int>(trackInputs()->trackInput(trackId()).kind) : 0;
}

QVariantList WaveTrackItem::inputDevices() const
{
    QVariantList result;
    if (!trackInputs()) {
        return result;
    }
    const record::TrackInput input = trackInputs()->trackInput(trackId());
    const std::string resolved = trackInputs()->resolvedDevice(record::TrackInput { input.kind, std::string() });

    QVariantMap automatic;
    automatic["text"] = resolved.empty()
                        //: Track input dropdown entry when no suitable device is connected
                        ? muse::qtrc("projectscene", "No device found")
                        //: Track input dropdown entry: follow the default device. %1 is the device it uses now
                        : muse::qtrc("projectscene", "Automatic (%1)").arg(QString::fromStdString(resolved));
    automatic["value"] = QString();
    result.append(automatic);

    for (const std::string& device : trackInputs()->availableDevices(input.kind)) {
        QVariantMap item;
        item["text"] = QString::fromStdString(device);
        item["value"] = QString::fromStdString(device);
        result.append(item);
    }
    return result;
}

int WaveTrackItem::inputDeviceIndex() const
{
    if (!trackInputs()) {
        return 0;
    }
    const record::TrackInput input = trackInputs()->trackInput(trackId());
    if (input.device.empty()) {
        return 0;
    }
    const auto devices = trackInputs()->availableDevices(input.kind);
    const auto it = std::find(devices.begin(), devices.end(), input.device);
    return it == devices.end() ? 0 : 1 + static_cast<int>(it - devices.begin());
}

void WaveTrackItem::setInputDeviceIndex(int index)
{
    if (!trackInputs()) {
        return;
    }
    record::TrackInput input = trackInputs()->trackInput(trackId());
    const auto devices = trackInputs()->availableDevices(input.kind);
    input.device = (index >= 1 && index <= static_cast<int>(devices.size())) ? devices[index - 1] : std::string();
    trackInputs()->setTrackInput(trackId(), input);
}

void WaveTrackItem::fitHeightToInputSource()
{
    if (!trackInputs() || trackInputs()->trackInput(trackId()).kind == record::TrackInputKind::Default) {
        return;
    }
    const auto project = globalContext() ? globalContext()->currentProject() : nullptr;
    const IProjectViewStatePtr viewState = project ? project->viewState() : nullptr;
    if (!viewState) {
        return;
    }
    // Only an untouched track (still at the plain default) grows; a height the user chose stays
    const int wanted = viewState->trackDefaultHeight(trackId());
    if (viewState->trackHeight(trackId()).val == viewState->trackDefaultHeight() && wanted > viewState->trackDefaultHeight()) {
        viewState->setTrackHeight(trackId(), wanted);
    }
}

// daw/main
bool WaveTrackItem::keyLocked() const
{
    return midiTrackNotes() && midiTrackNotes()->trackLocks(trackId()).key;
}

void WaveTrackItem::setKeyLocked(bool locked)
{
    if (midiTrackNotes()) {
        miditrack::TrackLocks locks = midiTrackNotes()->trackLocks(trackId());
        locks.key = locked;
        midiTrackNotes()->setTrackLocks(trackId(), locks);
    }
}
