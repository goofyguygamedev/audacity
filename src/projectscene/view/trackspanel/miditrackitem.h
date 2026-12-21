/*
* Audacity: A Digital Audio Editor
*
* daw/main: track header model of a MIDI track (phases C and D of .ai/notes/track-types.md):
* mute/solo/arm, the sound (SoundFont + instrument), preset patterns and the MIDI input device.
*/
#pragma once

#include <set>

#include <QHash>
#include <QVariantList>

#include <unordered_map>

#include "framework/global/iapplication.h"
#include "framework/interactive/iinteractive.h"
#include "framework/rcommand/icommanddispatcher.h"

#include "context/iglobalcontext.h"
#include "playback/iplayback.h"
#include "playback/itrackplaybackcontrol.h"
#include "record/irecordtrackinputs.h"
#include "miditrack/imidiinputdevices.h"
#include "miditrack/imidilibrary.h"
#include "miditrack/imiditracknotes.h"
#include "miditrack/ipatternactions.h"
#include "musiclibrary/ilibraryfavourites.h"
#include "voicemidi/ivoicemidi.h"
#include "trackedit/iselectioncontroller.h"
#include "trackedit/internal/itracknavigationcontroller.h"

#include "trackitem.h"

namespace au::projectscene {
//! The translated name of a General MIDI family (instrument picker, sampled instrument categories)
QString instrumentFamilyName(miditrack::InstrumentFamily family);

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
    //! Menu items ({id, title, subitems}): the instruments of the track's SoundFont, one submenu per
    //! General MIDI family (Piano … Sound FX), then the drum kits
    Q_PROPERTY(QVariantList instrumentMenu READ instrumentMenu NOTIFY soundMenusChanged)
    //! The name of the track's instrument, shown on the instrument picker
    Q_PROPERTY(QString instrumentName READ instrumentName NOTIFY soundChanged)
    //! Menu items ({id, title, subitems}): "Load MIDI file…", then one submenu per genre of the
    //! library patterns, ordered by kind (drums, bass, chords, melodies, arpeggios)
    Q_PROPERTY(QVariantList patternMenu READ patternMenu NOTIFY patternsChanged)
    //! daw/main: the menu id of the pattern being previewed (its play button in the menu); empty if none
    Q_PROPERTY(QString previewingPatternId READ previewingPatternId NOTIFY patternPreviewChanged)
    //! daw/main: the sound menu ({id, title, preview}): the default, each SoundFont, "Load sound file…",
    //! "Get more sounds…"; and the label of its button
    Q_PROPERTY(QVariantList soundFontMenu READ soundFontMenu NOTIFY soundMenusChanged)
    Q_PROPERTY(QString soundFontName READ soundFontName NOTIFY soundChanged)
    //! The instrument or sound menu item whose play button plays now (it shows stop)
    Q_PROPERTY(QString previewingSoundId READ previewingSoundId NOTIFY soundPreviewChanged)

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
    //! daw/main: the track plays what is hummed or sung into the microphone (ADR-0030)
    Q_PROPERTY(bool voiceInput READ voiceInput NOTIFY inputDevicesChanged)

    muse::GlobalInject<muse::IApplication> application;
    muse::GlobalInject<miditrack::IMidiInputDevices> midiInputDevices;
    muse::GlobalInject<miditrack::IMidiLibrary> midiLibrary;
    muse::GlobalInject<musiclibrary::ILibraryFavourites> favourites;
    muse::GlobalInject<voicemidi::IVoiceMidi> voiceMidi;

    muse::ContextInject<context::IGlobalContext> globalContext{ this };
    muse::ContextInject<playback::IPlayback> playback{ this };
    muse::ContextInject<playback::ITrackPlaybackControl> trackPlaybackControl{ this };
    muse::ContextInject<record::IRecordTrackInputs> trackInputs{ this };
    muse::ContextInject<miditrack::IMidiTrackNotes> midiTrackNotes{ this };
    muse::ContextInject<miditrack::IPatternActions> patternActions{ this };
    muse::ContextInject<trackedit::ISelectionController> selectionController{ this };
    muse::ContextInject<trackedit::ITrackNavigationController> trackNavigationController{ this };
    muse::ContextInject<muse::IInteractive> interactive{ this };
    muse::ContextInject<muse::rcommand::ICommandDispatcher> dispatcher{ this };

public:
    explicit MidiTrackItem(QObject* parent = nullptr);
    ~MidiTrackItem() override;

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
    QVariantList instrumentMenu() const;
    QString instrumentName() const;
    QVariantList patternMenu() const;

    //! Dropdown and menu activations
    Q_INVOKABLE void chooseSoundFont(int index);
    Q_INVOKABLE void handleInstrumentMenuItem(const QString& itemId);
    Q_INVOKABLE void handlePatternMenuItem(const QString& itemId);

    //! daw/main: play a pattern in a loop from its menu item (the track's sound if one was picked,
    //! else a sound that suits the pattern), or stop it if it is the one playing
    QString previewingPatternId() const;
    Q_INVOKABLE void togglePatternPreview(const QString& itemId);
    Q_INVOKABLE void stopPatternPreview();
    //! The pattern menu opened: load the preview's SoundFont in the background
    Q_INVOKABLE void preparePatternPreview();

    //! daw/main: the menus only carry their first level (submenus are big): a submenu's items, by its
    //! item's id (`lazySubmenu`), read when it opens
    Q_INVOKABLE QVariantList subMenu(const QString& itemId) const;

    QVariantList soundFontMenu() const;
    QString soundFontName() const;
    Q_INVOKABLE void handleSoundFontMenuItem(const QString& itemId);
    QString previewingSoundId() const;
    //! The play button of an instrument or sound: a scale and a chord (a beat on drum kits) with it
    Q_INVOKABLE void toggleSoundPreview(const QString& itemId);
    Q_INVOKABLE void stopSoundPreview();
    //! A sound menu opened: start loading the SoundFont its play buttons use
    Q_INVOKABLE void prepareSoundPreview();
    //! daw/main: the star of a pattern, instrument or SoundFont in the menus (the Library's favourites)
    Q_INVOKABLE void toggleFavourite(const QString& itemId);

    bool fitAllNotes() const;
    void setFitAllNotes(bool fit);
    QVariantList trackKeys() const;
    int trackKeyIndex() const;
    Q_INVOKABLE void chooseTrackKey(int index);
    //! Move the track's notes (±12 = an octave; other moves change the track's key too)
    Q_INVOKABLE void transposeTrack(int semitones);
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
    bool voiceInput() const;

signals:
    void soundChanged();
    void mixChanged();
    void pitchViewChanged();
    void locksChanged();
    void patternsChanged();
    void patternPreviewChanged();
    void soundPreviewChanged();
    //! The instrument and sound menus changed (the sound, the SoundFonts or a favourite)
    void soundMenusChanged();
    void soloChanged();
    void mutedChanged();
    void armedChanged();
    void inputDevicesChanged();

protected:
    bool isAudible() const override;

private:
    void loadMidiFile();
    void loadSoundFontFile();
    //! daw/main: the Sound packs window (optional SoundFont downloads)
    void openSoundPacks();
    void insertPattern(const miditrack::MidiPattern& pattern);
    //! Highlights this track and opens the Library panel (which adds to the highlighted MIDI track)
    void browseLibrary(const std::string& genre = std::string());
    //! Favourites and recently added patterns, as menu items (the Library's keys)
    QVariantList patternItems(const std::vector<std::string>& keys, size_t limit) const;
    QVariantMap patternItem(size_t index) const;
    void setPatterns(std::vector<miditrack::MidiPattern> patterns);
    //! daw/main: the pattern menu is cached in slices: its first level, and each submenu by id
    void rebuildPatternMenu() const;
    void rebuildPatternRootMenu() const;
    QVariantList genreSubMenu(size_t group) const;
    bool isPatternFavourite(size_t index) const;
    //! A favourite was starred or unstarred (or a pattern added to Recent): only the touched slices are rebuilt
    void onFavouritesChanged();
    void buildInstrumentMenu() const;
    std::string instrumentFavouriteKey(size_t index) const;
    void onPatternPreviewChanged();
    void chooseInstrument(int index);
    //! The index in m_instruments of the track's instrument; -1 if there are no instruments
    int instrumentIndex() const;
    //! Refresh the instrument list when the track's SoundFont changes
    void updateInstruments();

    miditrack::MidiTrackSoundInfo m_sound;
    std::string m_instrumentsPath;
    std::vector<miditrack::SoundFontInstrument> m_instruments;
    std::vector<miditrack::SampledInstrument> m_samples; //!< daw/main: instruments made from audio
    int m_currentSample = -1; //!< the track plays m_samples[m_currentSample]; -1: a SoundFont preset
    std::vector<miditrack::MidiPattern> m_patterns;
    std::unordered_map<std::string, size_t> m_patternByKey; //!< Library key (genre/kind/file) -> m_patterns index
    mutable QVariantList m_patternMenu; //!< built on first read after a change (it is big)
    mutable bool m_patternMenuValid = false;
    mutable QHash<QString, QVariantList> m_patternSubMenus;    //!< patternMenu's submenus, by item id
    std::vector<std::string> m_patternKeys;                    //!< Library key of each m_patterns entry
    std::vector<miditrack::PatternGroup> m_patternGroups;      //!< m_patterns by genre
    std::vector<size_t> m_patternGroupOf;                      //!< m_patterns index -> m_patternGroups index
    mutable std::set<std::string> m_favouritePatternKeys;      //!< favourite patterns when the slices were built
    mutable QVariantList m_instrumentMenu;
    mutable bool m_instrumentMenuValid = false;
    struct FavouriteSound {
        std::string soundFontName; //!< as the library names it
        std::string path;
        int bank = 0;
        int program = 0;
        std::string key;
    };
    mutable std::vector<FavouriteSound> m_favouriteSounds;     //!< "favsound:<n>": starred presets of other SoundFonts
    mutable QHash<QString, QVariantList> m_instrumentSubMenus; //!< instrumentMenu's submenus, by item id
    QString m_previewingSoundId;
    std::string m_previewingSoundKey; //!< soundPreviewKey of it, to notice another preview taking over
    std::string m_chosenDevice; //!< empty: automatic
    QString m_previewingPatternId;
};
}
