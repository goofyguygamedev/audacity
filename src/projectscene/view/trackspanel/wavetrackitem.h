/*
* Audacity: A Digital Audio Editor
*/
#pragma once

#include <array>

#include <QVariantList>

#include "framework/global/iapplication.h"

#include "playback/iplayback.h"
#include "playback/itrackplaybackcontrol.h"
#include "record/irecord.h"
#include "record/irecordtrackinputs.h" // daw/main
#include "miditrack/imiditracknotes.h" // daw/main: key lock
#include "context/iglobalcontext.h"

#include "trackitem.h"

namespace au::projectscene {
class WaveTrackItem : public TrackItem
{
    Q_OBJECT

    Q_PROPERTY(bool outputOnly READ outputOnly CONSTANT)
    Q_PROPERTY(int channelCount READ channelCount NOTIFY channelCountChanged)

    Q_PROPERTY(float leftChannelPressure READ leftChannelPressure NOTIFY leftChannelPressureChanged)
    Q_PROPERTY(float rightChannelPressure READ rightChannelPressure NOTIFY rightChannelPressureChanged)
    Q_PROPERTY(float leftChannelRMS READ leftChannelRMS NOTIFY leftChannelRMSChanged)
    Q_PROPERTY(float rightChannelRMS READ rightChannelRMS NOTIFY rightChannelRMSChanged)

    Q_PROPERTY(float volumeLevel READ volumeLevel NOTIFY volumeLevelChanged)
    Q_PROPERTY(int pan READ pan NOTIFY panChanged)
    Q_PROPERTY(bool solo READ solo WRITE setSolo NOTIFY soloChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)

    // daw/main: record arm and input source
    Q_PROPERTY(bool armed READ armed WRITE setArmed NOTIFY trackInputChanged)
    Q_PROPERTY(int inputKind READ inputKind NOTIFY trackInputChanged)
    Q_PROPERTY(QVariantList inputDevices READ inputDevices NOTIFY trackInputChanged)
    Q_PROPERTY(int inputDeviceIndex READ inputDeviceIndex WRITE setInputDeviceIndex NOTIFY trackInputChanged)
    //! daw/main: don't pitch-shift this track when the project key changes
    Q_PROPERTY(bool keyLocked READ keyLocked WRITE setKeyLocked NOTIFY keyLockedChanged)

    muse::GlobalInject<muse::IApplication> application;

    muse::ContextInject<playback::ITrackPlaybackControl> trackPlaybackControl{ this };
    muse::ContextInject<playback::IPlayback> playback{ this };
    muse::ContextInject<record::IRecord> record{ this };
    muse::ContextInject<record::IRecordTrackInputs> trackInputs{ this }; // daw/main
    muse::ContextInject<context::IGlobalContext> globalContext{ this }; // daw/main
    muse::ContextInject<miditrack::IMidiTrackNotes> midiTrackNotes{ this }; // daw/main

public:
    explicit WaveTrackItem(QObject* parent = nullptr);

    void init(const trackedit::Track& track) override;

    bool outputOnly() const;
    int channelCount() const;

    float leftChannelPressure() const;
    float rightChannelPressure() const;
    float leftChannelRMS() const;
    float rightChannelRMS() const;

    float volumeLevel() const;
    Q_INVOKABLE void setVolumeLevel(float volumeLevel, bool completed);

    int pan() const;
    Q_INVOKABLE void setPan(int pan, bool completed);

    bool solo() const;
    bool muted() const;

    // daw/main
    bool armed() const;
    void setArmed(bool armed);
    int inputKind() const;
    //! Dropdown model: [{text, value}], "Automatic (<device>)" first, then the suitable devices
    QVariantList inputDevices() const;
    int inputDeviceIndex() const;
    void setInputDeviceIndex(int index);
    bool keyLocked() const;
    void setKeyLocked(bool locked);

    void loadOutputParams(const audio::AudioOutputParams& newParams);

    const audio::AudioOutputParams& outputParams() const;

public slots:
    void setLeftChannelPressure(float leftChannelPressure);
    void setRightChannelPressure(float rightChannelPressure);
    void setLeftChannelRMS(float leftChannelRMS);
    void setRightChannelRMS(float rightChannelRMS);

    void setSolo(bool solo);
    void setMuted(bool mute);

signals:
    void channelCountChanged();

    void leftChannelPressureChanged(float leftChannelPressure);
    void rightChannelPressureChanged(float rightChannelPressure);
    void leftChannelRMSChanged(float leftChannelRMS);
    void rightChannelRMSChanged(float rightChannelRMS);

    void volumeLevelChanged(float volumeLevel);
    void panChanged(int pan);
    void soloChanged();
    void mutedChanged();

    void outputParamsChanged(const audio::AudioOutputParams& params);
    void trackInputChanged(); // daw/main
    void keyLockedChanged(); // daw/main

protected:
    void setAudioChannelVolumePressure(const trackedit::audioch_t chNum, const float newValue);
    void setAudioChannelRMS(const trackedit::audioch_t chNum, const float newValue);
    void resetAudioChannelsVolumePressure();
    void muteOrSoloChanged();

    bool isAudible() const override;

    //! daw/main: give a track at the plain default height room for its input-device row
    void fitHeightToInputSource();

private:
    audio::AudioOutputParams m_outParams;

    float m_leftChannelPressure = playback::MIN_DISPLAYED_DBFS;
    float m_rightChannelPressure = playback::MIN_DISPLAYED_DBFS;
    float m_leftChannelRMS = playback::MIN_DISPLAYED_DBFS;
    float m_rightChannelRMS = playback::MIN_DISPLAYED_DBFS;

    bool m_outputOnly = false;

    struct ChannelLevels {
        float pressure = playback::MIN_DISPLAYED_DBFS;
        float rms = playback::MIN_DISPLAYED_DBFS;
    };
    using TrackLevels = std::array<ChannelLevels, 2>;

    //! Playback and input can both reach a track's meter: the louder one is shown
    void showSignal(TrackLevels& levels, const trackedit::audioch_t chNum, const audio::MeterSignal& meterSignal);

    TrackLevels m_playbackLevels;
    TrackLevels m_inputLevels;
};
}
