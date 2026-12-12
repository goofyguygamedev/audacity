/*
* Audacity: A Digital Audio Editor
*
* daw/main: model of the "Make MIDI instrument from audio" dialog (audio track menu): which part of
* the track to sample, how the keys play it, where to save it. Previews live on the MIDI keyboard
* and the on-screen keys while the dialog is open.
*/
#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"
#include "framework/interactive/iinteractive.h"

#include "miditrack/imidilibrary.h"
#include "miditrack/isampleinstruments.h"

namespace au::projectscene {
class SampleToInstrumentModel : public QObject, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    muse::GlobalInject<miditrack::IMidiLibrary> midiLibrary;
    muse::ContextInject<miditrack::ISampleInstruments> sampleInstruments{ this };
    muse::ContextInject<muse::IInteractive> interactive{ this };

    // The track
    //! Editing a saved instrument (loadSaved) rather than making a new one from a track
    Q_PROPERTY(bool editing READ editing NOTIFY loaded)
    Q_PROPERTY(QString trackName READ trackName NOTIFY loaded)
    Q_PROPERTY(bool isStereo READ isStereo NOTIFY loaded)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY loaded)
    //! The span the waveform shows: the track's audio, widened to the selection
    Q_PROPERTY(double viewStart READ viewStart NOTIFY loaded)
    Q_PROPERTY(double viewEnd READ viewEnd NOTIFY loaded)
    //! (min, max) pairs over the view
    Q_PROPERTY(QVariantList peaks READ peaks NOTIFY loaded)

    // Where to sample from
    //! [{text, value}]: "Selection", "Whole track", "Custom"
    Q_PROPERTY(QVariantList sourceOptions READ sourceOptions NOTIFY loaded)
    Q_PROPERTY(int source READ source WRITE setSource NOTIFY rangeChanged)
    Q_PROPERTY(double rangeStart READ rangeStart WRITE setRangeStart NOTIFY rangeChanged)
    Q_PROPERTY(double rangeEnd READ rangeEnd WRITE setRangeEnd NOTIFY rangeChanged)
    Q_PROPERTY(double maxLength READ maxLength CONSTANT)

    // Saving
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY settingsChanged)
    //! [{text, value}]: the premade categories, then the custom folders, then "New folder…"
    Q_PROPERTY(QVariantList categories READ categories NOTIFY categoriesChanged)
    Q_PROPERTY(int categoryIndex READ categoryIndex WRITE setCategoryIndex NOTIFY settingsChanged)
    Q_PROPERTY(bool isNewCategory READ isNewCategory NOTIFY settingsChanged)
    Q_PROPERTY(QString newCategoryName READ newCategoryName WRITE setNewCategoryName NOTIFY settingsChanged)
    Q_PROPERTY(bool newMidiTrack READ newMidiTrack WRITE setNewMidiTrack NOTIFY settingsChanged)

    // How the keys play it
    Q_PROPERTY(QVariantList modeOptions READ modeOptions CONSTANT)
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY settingsChanged)
    //! [{text, value}]: "Detect (…)" (value -1), then C1..C7
    Q_PROPERTY(QVariantList rootKeys READ rootKeys NOTIFY analysisChanged)
    Q_PROPERTY(int rootKey READ rootKey WRITE setRootKey NOTIFY settingsChanged)
    Q_PROPERTY(bool loop READ loop WRITE setLoop NOTIFY settingsChanged)
    Q_PROPERTY(double loopStart READ loopStart WRITE setLoopStart NOTIFY settingsChanged)
    Q_PROPERTY(double release READ release WRITE setRelease NOTIFY settingsChanged)

    Q_PROPERTY(QVariantList sliceMethodOptions READ sliceMethodOptions CONSTANT)
    Q_PROPERTY(int sliceMethod READ sliceMethod WRITE setSliceMethod NOTIFY settingsChanged)
    Q_PROPERTY(int sliceCount READ sliceCount WRITE setSliceCount NOTIFY settingsChanged)
    //! [{text, value}]: grid lengths in quarter notes
    Q_PROPERTY(QVariantList gridOptions READ gridOptions CONSTANT)
    Q_PROPERTY(double gridBeats READ gridBeats WRITE setGridBeats NOTIFY settingsChanged)
    Q_PROPERTY(double sensitivity READ sensitivity WRITE setSensitivity NOTIFY settingsChanged)
    //! [{text, value}]: C0..C8 keys for the first slice
    Q_PROPERTY(QVariantList firstKeyOptions READ firstKeyOptions CONSTANT)
    Q_PROPERTY(int firstKey READ firstKey WRITE setFirstKey NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList sliceEndOptions READ sliceEndOptions CONSTANT)
    Q_PROPERTY(int sliceEnd READ sliceEnd WRITE setSliceEnd NOTIFY settingsChanged)
    Q_PROPERTY(bool oneShot READ oneShot WRITE setOneShot NOTIFY settingsChanged)

    Q_PROPERTY(bool normalize READ normalize WRITE setNormalize NOTIFY settingsChanged)
    Q_PROPERTY(bool keepStereo READ keepStereo WRITE setKeepStereo NOTIFY settingsChanged)
    //! Volume change in dB after normalizing
    Q_PROPERTY(double gainDb READ gainDb WRITE setGainDb NOTIFY settingsChanged)
    Q_PROPERTY(double minGainDb READ minGainDb CONSTANT)
    Q_PROPERTY(double maxGainDb READ maxGainDb CONSTANT)
    //! Loudest sample of the instrument as it will be saved, dBFS; above 0 it clips
    Q_PROPERTY(double peakDb READ peakDb NOTIFY analysisChanged)

    // Results
    //! Slice starts in seconds (absolute, for the waveform)
    Q_PROPERTY(QVariantList sliceTimes READ sliceTimes NOTIFY analysisChanged)
    //! What the keys will do, e.g. "16 slices on C2–D#3"
    Q_PROPERTY(QString summary READ summary NOTIFY analysisChanged)
    //! The lowest and highest key that make a sound, for the on-screen keyboard
    Q_PROPERTY(int lowKey READ lowKey NOTIFY analysisChanged)
    Q_PROPERTY(int highKey READ highKey NOTIFY analysisChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY analysisChanged)
    Q_PROPERTY(bool previewing READ previewing NOTIFY analysisChanged)

public:
    explicit SampleToInstrumentModel(QObject* parent = nullptr);
    ~SampleToInstrumentModel() override;

    //! From a clip's menu, `clipStart`/`clipEnd` are its range (else negative)
    Q_INVOKABLE void load(int trackId, double clipStart = -1.0, double clipEnd = -1.0);
    //! Edit the saved instrument at `path` (its .sf2): its saved source audio and settings
    Q_INVOKABLE void loadSaved(const QString& path);
    //! Saves the instrument; true on success (the dialog closes)
    Q_INVOKABLE bool create();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void previewNote(int key, bool on);
    Q_INVOKABLE QString keyName(int key) const;
    //! (min, max) pairs over [start, end), for the zoomed waveform
    Q_INVOKABLE QVariantList peaksFor(double start, double end, int buckets) const;

    bool editing() const;
    QString trackName() const;
    bool isStereo() const;
    bool hasSelection() const;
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
    double maxLength() const;

    QString name() const;
    void setName(const QString& name);
    QVariantList categories() const;
    int categoryIndex() const;
    void setCategoryIndex(int index);
    bool isNewCategory() const;
    QString newCategoryName() const;
    void setNewCategoryName(const QString& name);
    bool newMidiTrack() const;
    void setNewMidiTrack(bool on);

    QVariantList modeOptions() const;
    int mode() const;
    void setMode(int mode);
    QVariantList rootKeys() const;
    int rootKey() const;
    void setRootKey(int key);
    bool loop() const;
    void setLoop(bool on);
    double loopStart() const;
    void setLoopStart(double v);
    double release() const;
    void setRelease(double v);

    QVariantList sliceMethodOptions() const;
    int sliceMethod() const;
    void setSliceMethod(int m);
    int sliceCount() const;
    void setSliceCount(int n);
    QVariantList gridOptions() const;
    double gridBeats() const;
    void setGridBeats(double v);
    double sensitivity() const;
    void setSensitivity(double v);
    QVariantList firstKeyOptions() const;
    int firstKey() const;
    void setFirstKey(int key);
    QVariantList sliceEndOptions() const;
    int sliceEnd() const;
    void setSliceEnd(int e);
    bool oneShot() const;
    void setOneShot(bool on);

    bool normalize() const;
    void setNormalize(bool on);
    bool keepStereo() const;
    void setKeepStereo(bool on);
    double gainDb() const;
    void setGainDb(double db);
    double minGainDb() const;
    double maxGainDb() const;
    double peakDb() const;

    QVariantList sliceTimes() const;
    QString summary() const;
    int lowKey() const;
    int highKey() const;
    QString errorText() const;
    bool previewing() const;

signals:
    void loaded();
    void rangeChanged();
    void settingsChanged();
    void categoriesChanged();
    void analysisChanged();

private:
    enum Source { FromSelection = 0, WholeTrack, Custom, FromClip };

    //! Re-analyse and rebuild the preview a moment after the last change
    void scheduleUpdate();
    void update();
    miditrack::SampleInstrumentSettings settings() const;
    std::string categoryFolder() const;
    void setRange(double start, double end, int source);
    bool hasClip() const;
    void loadCategories();
    void finishLoad();

    template<typename T>
    void change(T& field, const T& value)
    {
        if (field == value) {
            return;
        }
        field = value;
        emit settingsChanged();
        scheduleUpdate();
    }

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

    miditrack::SampleInstrumentSettings m_settings;
    std::vector<std::string> m_customCategories;
    int m_categoryIndex = 0;
    bool m_categoryChosen = false;
    QString m_newCategoryName;
    bool m_newMidiTrack = true;
    bool m_editing = false;

    miditrack::SampleAnalysis m_analysis;
    QString m_error;
    bool m_previewing = false;

    QTimer m_updateTimer;
};
}
