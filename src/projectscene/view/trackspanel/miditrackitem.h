/*
* Audacity: A Digital Audio Editor
*
* daw/main: track header model of a MIDI track (phases C and D of .ai/notes/track-types.md):
* mute/solo/arm, the sound (SoundFont + instrument), preset patterns and the MIDI input device.
*/
#pragma once

#include <QVariantList>

#include "framework/global/iapplication.h"
#include "framework/interactive/iinteractive.h"

#include "context/iglobalcontext.h"
#include "playback/iplayback.h"
#include "playback/itrackplaybackcontrol.h"
#include "record/irecordtrackinputs.h"
#include "miditrack/imidiinputdevices.h"
#include "miditrack/imidilibrary.h"
#include "miditrack/imiditracknotes.h"

#include "trackitem.h"

namespace au::projectscene {
class MidiTrackItem : public TrackItem
{
    Q_OBJECT

    //! Volume in dB and pan -100..100, like an audio track's slider and knob
    Q_PROPERTY(float volumeLevel READ volumeLevel NOTIFY mixChanged)
    Q_PROPERTY(int pan READ pan NOTIFY mixChanged)

    Q_PROPERTY(bool solo READ solo WRITE setSolo NOTIFY soloChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(bool armed READ armed WRITE setArmed NOTIFY armedChanged)

    //! [{text, value}]: "Default (<name>)", the library SoundFonts, then "Load sound file…"
    Q_PROPERTY(QVariantList soundFonts READ soundFonts NOTIFY soundChanged)
    Q_PROPERTY(int soundFontIndex READ soundFontIndex NOTIFY soundChanged)
    //! [{text, value}]: the instruments of the track's SoundFont; drum kits last
    Q_PROPERTY(QVariantList instruments READ instruments NOTIFY soundChanged)
    Q_PROPERTY(int instrumentIndex READ instrumentIndex NOTIFY soundChanged)
    //! [{text, value}]: "Add pattern…" title entry, "Load MIDI file…", then the library patterns
    Q_PROPERTY(QVariantList patterns READ patterns NOTIFY patternsChanged)

    //! true: the track shows all its notes; false: a zoomed-in range the user can scroll and zoom
    Q_PROPERTY(bool fitAllNotes READ fitAllNotes WRITE setFitAllNotes NOTIFY pitchViewChanged)
    //! The track's own key: [{text, value}], "Project key (…)" first, then C..B major, C..B minor
    Q_PROPERTY(QVariantList trackKeys READ trackKeys NOTIFY locksChanged)
    Q_PROPERTY(int trackKeyIndex READ trackKeyIndex NOTIFY locksChanged)
    //! The track's tempo (its own, else the project's)
    Q_PROPERTY(double trackTempo READ trackTempo NOTIFY locksChanged)
    //! Linked (default): follows the project tempo; unlinked: its own tempo, editable
    Q_PROPERTY(bool tempoLinked READ tempoLinked WRITE setTempoLinked NOTIFY locksChanged)

    //! Don't follow the project key / tempo
    Q_PROPERTY(bool keyLocked READ keyLocked WRITE setKeyLocked NOTIFY locksChanged)
    Q_PROPERTY(bool tempoLocked READ tempoLocked WRITE setTempoLocked NOTIFY locksChanged)

    //! The MIDI input devices; "Automatic (<device>)" first. Shared by all MIDI tracks for now.
    Q_PROPERTY(QVariantList inputDevices READ inputDevices NOTIFY inputDevicesChanged)
    Q_PROPERTY(int inputDeviceIndex READ inputDeviceIndex WRITE setInputDeviceIndex NOTIFY inputDevicesChanged)

    muse::GlobalInject<muse::IApplication> application;
    muse::GlobalInject<miditrack::IMidiInputDevices> midiInputDevices;
    muse::GlobalInject<miditrack::IMidiLibrary> midiLibrary;

    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<playback::IPlayback> playback{ this };
    muse::ContextInject<playback::ITrackPlaybackControl> trackPlaybackControl{ this };
    muse::ContextInject<record::IRecordTrackInputs> trackInputs{ this };
    muse::ContextInject<miditrack::IMidiTrackNotes> midiTrackNotes{ this };
    muse::ContextInject<muse::IInteractive> interactive{ this };

public:
    explicit MidiTrackItem(QObject* parent = nullptr);

    void init(const trackedit::Track& track) override;

    float volumeLevel() const;
    Q_INVOKABLE void setVolumeLevel(float volumeLevel, bool completed);
    int pan() const;
    Q_INVOKABLE void setPan(int pan, bool completed);

    bool solo() const;
    void setSolo(bool solo);
    bool muted() const;
    void setMuted(bool muted);
    bool armed() const;
    void setArmed(bool armed);

    QVariantList soundFonts() const;
    int soundFontIndex() const;
    QVariantList instruments() const;
    int instrumentIndex() const;
    QVariantList patterns() const;

    //! Dropdown activations
    Q_INVOKABLE void chooseSoundFont(int index);
    Q_INVOKABLE void chooseInstrument(int index);
    Q_INVOKABLE void choosePattern(int index);

    bool fitAllNotes() const;
    void setFitAllNotes(bool fit);
    QVariantList trackKeys() const;
    int trackKeyIndex() const;
    Q_INVOKABLE void chooseTrackKey(int index);
    double trackTempo() const;
    Q_INVOKABLE void setTrackTempo(double tempo);
    bool tempoLinked() const;
    void setTempoLinked(bool linked);

    bool keyLocked() const;
    void setKeyLocked(bool locked);
    bool tempoLocked() const;
    void setTempoLocked(bool locked);

    QVariantList inputDevices() const;
    int inputDeviceIndex() const;
    void setInputDeviceIndex(int index);

signals:
    void soundChanged();
    void mixChanged();
    void pitchViewChanged();
    void locksChanged();
    void patternsChanged();
    void soloChanged();
    void mutedChanged();
    void armedChanged();
    void inputDevicesChanged();

protected:
    bool isAudible() const override;

private:
    void loadMidiFile();
    void loadSoundFontFile();
    void insertPattern(const miditrack::MidiPattern& pattern);
    //! Refresh the instrument list when the track's SoundFont changes
    void updateInstruments();

    miditrack::MidiTrackSoundInfo m_sound;
    std::string m_instrumentsPath;
    std::vector<miditrack::SoundFontInstrument> m_instruments;
    std::vector<miditrack::MidiPattern> m_patterns;
    std::string m_chosenDevice; //!< empty: automatic
};
}
