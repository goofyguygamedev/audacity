/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "sampletoinstrumentmodel.h"

#include <algorithm>
#include <cmath>

#include "framework/global/translation.h"

#include "../trackspanel/miditrackitem.h"

using namespace au::projectscene;
using namespace au::miditrack;

namespace {
//! Buckets of the waveform view
constexpr int PEAK_BUCKETS = 640;
constexpr double MIN_LENGTH = 0.01;

QVariantMap entry(const QString& text, const QVariant& value)
{
    return QVariantMap { { "text", text }, { "value", value } };
}

QString seconds(double s)
{
    //: A time in seconds with one or two decimals, e.g. "1.25 s"
    return muse::qtrc("projectscene", "%1 s").arg(QString::number(s, 'f', s < 10 ? 2 : 1));
}
}

SampleToInstrumentModel::SampleToInstrumentModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(250);
    connect(&m_updateTimer, &QTimer::timeout, this, &SampleToInstrumentModel::update);
}

SampleToInstrumentModel::~SampleToInstrumentModel()
{
    if (m_previewing && sampleInstruments()) {
        sampleInstruments()->stopPreview();
    }
    if (m_editing && sampleInstruments()) {
        sampleInstruments()->closeSavedInstrument();
    }
}

bool SampleToInstrumentModel::hasClip() const
{
    return m_clipEnd > m_clipStart + MIN_LENGTH && m_clipStart >= 0.0;
}

void SampleToInstrumentModel::load(int trackId, double clipStart, double clipEnd)
{
    m_trackId = trackId;
    m_clipStart = clipStart;
    m_clipEnd = clipEnd;
    m_info = sampleInstruments() ? sampleInstruments()->sourceInfo(m_trackId) : SampleSourceInfo {};
    if (!m_info.valid) {
        //: "Make MIDI instrument from audio" dialog: the track isn't an audio track (or is gone)
        m_error = muse::qtrc("projectscene", "This track has no audio to sample.");
        emit loaded();
        emit analysisChanged();
        return;
    }

    m_viewStart = m_info.trackStart;
    m_viewEnd = std::max(m_info.trackEnd, m_info.trackStart + MIN_LENGTH);
    if (m_info.hasSelection) {
        m_viewStart = std::min(m_viewStart, m_info.selectionStart);
        m_viewEnd = std::max(m_viewEnd, m_info.selectionEnd);
    }
    if (hasClip()) {
        m_viewStart = std::min(m_viewStart, m_clipStart);
        m_viewEnd = std::max(m_viewEnd, m_clipEnd);
    }
    m_peaks.clear();
    for (const float v : sampleInstruments()->peaks(m_trackId, m_viewStart, m_viewEnd, PEAK_BUCKETS)) {
        m_peaks << v;
    }

    //: Default name of an instrument made from audio; %1 is the track name
    m_settings.name = muse::qtrc("projectscene", "%1 sample").arg(QString::fromStdString(m_info.trackName)).toStdString();
    m_settings.tempo = m_info.tempo;
    m_settings.rootKey = -1;
    m_settings.stereo = m_info.channels > 1;

    loadCategories();
    m_categoryIndex = static_cast<int>(InstrumentFamily::SynthEffects);

    if (hasClip()) {
        setRange(m_clipStart, m_clipEnd, FromClip);
    } else if (m_info.hasSelection) {
        setRange(m_info.selectionStart, m_info.selectionEnd, FromSelection);
    } else {
        setRange(m_info.trackStart, std::min(m_info.trackEnd, m_info.trackStart + MAX_SAMPLE_SECONDS), WholeTrack);
    }
    finishLoad();
}

void SampleToInstrumentModel::loadCategories()
{
    m_customCategories = midiLibrary() ? midiLibrary()->customSampleCategories() : std::vector<std::string> {};
    if (midiLibrary()) {
        midiLibrary()->soundFontsChanged().onNotify(this, [this]() {
            // Keep the chosen folder chosen when the list changes
            const std::string current = categoryFolder();
            m_customCategories = midiLibrary()->customSampleCategories();
            const auto it = std::find(m_customCategories.begin(), m_customCategories.end(), current);
            if (it != m_customCategories.end()) {
                m_categoryIndex = INSTRUMENT_FAMILY_COUNT + static_cast<int>(it - m_customCategories.begin());
            }
            emit categoriesChanged();
            emit settingsChanged();
        }, muse::async::Asyncable::Mode::SetReplace);
    }
}

void SampleToInstrumentModel::finishLoad()
{
    emit loaded();
    emit categoriesChanged();
    emit settingsChanged();
    m_updateTimer.stop();
    update();
}

void SampleToInstrumentModel::loadSaved(const QString& path)
{
    m_editing = true;
    m_trackId = SAVED_INSTRUMENT_SOURCE;
    const muse::RetVal<SampleInstrumentSettings> opened = sampleInstruments()
                                                          ? sampleInstruments()->openSavedInstrument(path.toStdString())
                                                          : muse::RetVal<SampleInstrumentSettings> {};
    m_info = opened.ret ? sampleInstruments()->sourceInfo(m_trackId) : SampleSourceInfo {};
    if (!m_info.valid) {
        m_error = opened.ret.text().empty() ? muse::qtrc("projectscene", "This instrument can't be edited.")
                  : QString::fromStdString(opened.ret.text());
        emit loaded();
        emit analysisChanged();
        return;
    }
    m_settings = opened.val;
    m_settings.tempo = m_info.tempo; // a beat grid follows this project's tempo

    m_viewStart = 0.0;
    m_viewEnd = std::max(m_info.trackEnd, MIN_LENGTH);
    m_peaks.clear();
    for (const float v : sampleInstruments()->peaks(m_trackId, m_viewStart, m_viewEnd, PEAK_BUCKETS)) {
        m_peaks << v;
    }

    loadCategories();
    const auto& premade = sampleCategoryFolders();
    const auto inPremade = std::find(premade.begin(), premade.end(), m_settings.category);
    const auto inCustom = std::find(m_customCategories.begin(), m_customCategories.end(), m_settings.category);
    if (inPremade != premade.end()) {
        m_categoryIndex = static_cast<int>(inPremade - premade.begin());
    } else if (inCustom != m_customCategories.end()) {
        m_categoryIndex = INSTRUMENT_FAMILY_COUNT + static_cast<int>(inCustom - m_customCategories.begin());
    } else {
        m_categoryIndex = INSTRUMENT_FAMILY_COUNT + static_cast<int>(m_customCategories.size()); // "New folder…"
        m_newCategoryName = QString::fromStdString(m_settings.category);
    }
    m_categoryChosen = true;
    m_newMidiTrack = false;

    setRange(0.0, std::min(m_info.trackEnd, MAX_SAMPLE_SECONDS), WholeTrack);
    finishLoad();
}

bool SampleToInstrumentModel::editing() const
{
    return m_editing;
}

void SampleToInstrumentModel::setRange(double start, double end, int source)
{
    start = std::max(0.0, start);
    end = std::max(end, start + MIN_LENGTH);
    end = std::min(end, start + MAX_SAMPLE_SECONDS);
    if (start == m_start && end == m_end && source == m_source) {
        return;
    }
    m_start = start;
    m_end = end;
    m_source = source;
    emit rangeChanged();
    scheduleUpdate();
}

void SampleToInstrumentModel::scheduleUpdate()
{
    m_updateTimer.start();
}

SampleInstrumentSettings SampleToInstrumentModel::settings() const
{
    SampleInstrumentSettings s = m_settings;
    s.category = categoryFolder();
    return s;
}

std::string SampleToInstrumentModel::categoryFolder() const
{
    const int premade = static_cast<int>(sampleCategoryFolders().size());
    if (m_categoryIndex < premade) {
        return sampleCategoryFolders()[static_cast<size_t>(std::max(0, m_categoryIndex))];
    }
    const int custom = m_categoryIndex - premade;
    if (custom < static_cast<int>(m_customCategories.size())) {
        return m_customCategories[static_cast<size_t>(custom)];
    }
    return m_newCategoryName.trimmed().toStdString();
}

void SampleToInstrumentModel::update()
{
    if (!m_info.valid || !sampleInstruments()) {
        return;
    }
    m_analysis = sampleInstruments()->analyze(m_trackId, m_start, m_end, settings());
    const muse::Ret ret = sampleInstruments()->startPreview(m_trackId, m_start, m_end, settings());
    m_previewing = ret.success();
    m_error = ret.success() ? QString() : QString::fromStdString(ret.text());
    emit analysisChanged();
}

bool SampleToInstrumentModel::create()
{
    if (!m_info.valid || !sampleInstruments()) {
        return false;
    }
    if (isNewCategory() && m_newCategoryName.trimmed().isEmpty()) {
        //: "Make MIDI instrument from audio" dialog: "New folder…" is chosen but has no name
        m_error = muse::qtrc("projectscene", "Type a name for the new folder.");
        emit analysisChanged();
        return false;
    }
    m_updateTimer.stop();
    const muse::RetVal<std::string> saved = sampleInstruments()->createInstrument(m_trackId, m_start, m_end, settings(),
                                                                                  m_newMidiTrack && !m_editing);
    m_previewing = false;
    if (!saved.ret) {
        m_error = QString::fromStdString(saved.ret.text());
        emit analysisChanged();
        return false;
    }
    return true;
}

void SampleToInstrumentModel::cancel()
{
    m_updateTimer.stop();
    if (m_previewing && sampleInstruments()) {
        sampleInstruments()->stopPreview();
    }
    m_previewing = false;
}

void SampleToInstrumentModel::previewNote(int key, bool on)
{
    if (sampleInstruments()) {
        sampleInstruments()->previewNote(key, on);
    }
}

QString SampleToInstrumentModel::keyName(int key) const
{
    return QString::fromStdString(midiNoteName(key));
}

// ---- the track

QString SampleToInstrumentModel::trackName() const { return QString::fromStdString(m_info.trackName); }
bool SampleToInstrumentModel::isStereo() const { return m_info.channels > 1; }
bool SampleToInstrumentModel::hasSelection() const { return m_info.hasSelection; }
double SampleToInstrumentModel::viewStart() const { return m_viewStart; }
double SampleToInstrumentModel::viewEnd() const { return m_viewEnd; }
QVariantList SampleToInstrumentModel::peaks() const { return m_peaks; }

// ---- range

QVariantList SampleToInstrumentModel::sourceOptions() const
{
    QVariantList result;
    if (hasClip()) {
        //: Where to sample from: the clip whose menu opened the dialog
        result << entry(muse::qtrc("projectscene", "This clip"), FromClip);
    }
    if (m_info.hasSelection) {
        //: Where to sample from: the time range selected on the track
        result << entry(muse::qtrc("projectscene", "Selection"), FromSelection);
    }
    if (m_editing) {
        //: Editing a sampled instrument: use all of the audio it was made from
        result << entry(muse::qtrc("projectscene", "All of it"), WholeTrack);
    } else {
        //: Where to sample from: all of the track's audio
        result << entry(muse::qtrc("projectscene", "Whole track"), WholeTrack);
    }
    //: Where to sample from: a range set by dragging on the waveform or typing times
    result << entry(muse::qtrc("projectscene", "Custom"), Custom);
    return result;
}

int SampleToInstrumentModel::source() const { return m_source; }

void SampleToInstrumentModel::setSource(int source)
{
    switch (source) {
    case FromClip:
        if (hasClip()) {
            setRange(m_clipStart, m_clipEnd, FromClip);
        }
        break;
    case FromSelection:
        if (m_info.hasSelection) {
            setRange(m_info.selectionStart, m_info.selectionEnd, FromSelection);
        }
        break;
    case WholeTrack:
        setRange(m_info.trackStart, m_info.trackEnd, WholeTrack);
        break;
    default:
        setRange(m_start, m_end, Custom);
        break;
    }
}

double SampleToInstrumentModel::rangeStart() const { return m_start; }
void SampleToInstrumentModel::setRangeStart(double t)
{
    t = std::clamp(t, m_viewStart, m_end - MIN_LENGTH);
    setRange(t, std::min(m_end, t + MAX_SAMPLE_SECONDS), Custom);
}

double SampleToInstrumentModel::rangeEnd() const { return m_end; }
void SampleToInstrumentModel::setRangeEnd(double t)
{
    t = std::clamp(t, m_start + MIN_LENGTH, std::max(m_viewEnd, m_start + MIN_LENGTH));
    setRange(m_start, t, Custom);
}

double SampleToInstrumentModel::maxLength() const { return MAX_SAMPLE_SECONDS; }

// ---- saving

QString SampleToInstrumentModel::name() const { return QString::fromStdString(m_settings.name); }
void SampleToInstrumentModel::setName(const QString& name)
{
    // The name doesn't change the sound: no preview rebuild
    if (name.toStdString() != m_settings.name) {
        m_settings.name = name.toStdString();
        emit settingsChanged();
    }
}

QVariantList SampleToInstrumentModel::categories() const
{
    QVariantList result;
    int index = 0;
    for (int f = 0; f < INSTRUMENT_FAMILY_COUNT; ++f) {
        result << entry(instrumentFamilyName(static_cast<InstrumentFamily>(f)), index++);
    }
    for (const std::string& c : m_customCategories) {
        //: A custom folder of sampled instruments in the category dropdown; %1 is its name
        result << entry(muse::qtrc("projectscene", "%1 (my folder)").arg(QString::fromStdString(c)), index++);
    }
    //: Category dropdown: make a new folder for the instrument
    result << entry(muse::qtrc("projectscene", "New folder…"), index++);
    return result;
}

int SampleToInstrumentModel::categoryIndex() const { return m_categoryIndex; }
void SampleToInstrumentModel::setCategoryIndex(int index)
{
    m_categoryChosen = true;
    if (index != m_categoryIndex) {
        m_categoryIndex = index;
        emit settingsChanged();
    }
}

bool SampleToInstrumentModel::isNewCategory() const
{
    return m_categoryIndex >= INSTRUMENT_FAMILY_COUNT + static_cast<int>(m_customCategories.size());
}

QString SampleToInstrumentModel::newCategoryName() const { return m_newCategoryName; }
void SampleToInstrumentModel::setNewCategoryName(const QString& name)
{
    if (name != m_newCategoryName) {
        m_newCategoryName = name;
        emit settingsChanged();
    }
}

bool SampleToInstrumentModel::newMidiTrack() const { return m_newMidiTrack; }
void SampleToInstrumentModel::setNewMidiTrack(bool on)
{
    if (on != m_newMidiTrack) {
        m_newMidiTrack = on;
        emit settingsChanged();
    }
}

// ---- how the keys play it

QVariantList SampleToInstrumentModel::modeOptions() const
{
    return {
        //: Sample mode: every key plays the whole sound, higher or lower
        entry(muse::qtrc("projectscene", "Pitched"), static_cast<int>(SampleMode::Pitched)),
        //: Sample mode: each key plays a different part of the sound
        entry(muse::qtrc("projectscene", "Sliced"), static_cast<int>(SampleMode::Sliced)),
    };
}

int SampleToInstrumentModel::mode() const { return static_cast<int>(m_settings.mode); }
void SampleToInstrumentModel::setMode(int mode)
{
    // Until a category is chosen, follow the mode: slices are usually drum hits
    if (!m_categoryChosen) {
        m_categoryIndex = static_cast<int>(mode == static_cast<int>(SampleMode::Sliced) ? InstrumentFamily::DrumKits
                                           : InstrumentFamily::SynthEffects);
    }
    change(m_settings.mode, static_cast<SampleMode>(mode));
}

QVariantList SampleToInstrumentModel::rootKeys() const
{
    QVariantList result;
    const QString detected = m_analysis.detectedKey >= 0 ? QString::fromStdString(midiNoteName(m_analysis.detectedKey))
                             //: Root note detection found no clear pitch: C4 is used
                             : muse::qtrc("projectscene", "no clear pitch, C4");
    //: Root note dropdown: find the sound's pitch automatically; %1 is the note found, e.g. "A3"
    result << entry(muse::qtrc("projectscene", "Detect (%1)").arg(detected), -1);
    for (int key = 24; key <= 108; ++key) {
        result << entry(QString::fromStdString(midiNoteName(key)), key);
    }
    return result;
}

int SampleToInstrumentModel::rootKey() const { return m_settings.rootKey; }
void SampleToInstrumentModel::setRootKey(int key) { change(m_settings.rootKey, key); }
bool SampleToInstrumentModel::loop() const { return m_settings.loop; }
void SampleToInstrumentModel::setLoop(bool on) { change(m_settings.loop, on); }
double SampleToInstrumentModel::loopStart() const { return m_settings.loopStart; }
void SampleToInstrumentModel::setLoopStart(double v) { change(m_settings.loopStart, std::clamp(v, 0.0, 0.95)); }
double SampleToInstrumentModel::release() const { return m_settings.releaseSeconds; }
void SampleToInstrumentModel::setRelease(double v) { change(m_settings.releaseSeconds, std::clamp(v, 0.0, 10.0)); }

QVariantList SampleToInstrumentModel::sliceMethodOptions() const
{
    return {
        //: Slice method: cut the sound into a number of parts of the same length
        entry(muse::qtrc("projectscene", "Equal parts"), static_cast<int>(SliceMethod::EqualParts)),
        //: Slice method: cut the sound on the beat grid at the project tempo
        entry(muse::qtrc("projectscene", "Beat grid"), static_cast<int>(SliceMethod::BeatGrid)),
        //: Slice method: cut the sound at each hit or attack (drum hits, plucked notes)
        entry(muse::qtrc("projectscene", "At each hit"), static_cast<int>(SliceMethod::Transients)),
    };
}

int SampleToInstrumentModel::sliceMethod() const { return static_cast<int>(m_settings.sliceMethod); }
void SampleToInstrumentModel::setSliceMethod(int m) { change(m_settings.sliceMethod, static_cast<SliceMethod>(m)); }
int SampleToInstrumentModel::sliceCount() const { return m_settings.sliceCount; }
void SampleToInstrumentModel::setSliceCount(int n) { change(m_settings.sliceCount, std::clamp(n, MIN_SLICES, MAX_SLICES)); }

QVariantList SampleToInstrumentModel::gridOptions() const
{
    return {
        //: Beat-grid slice length
        entry(muse::qtrc("projectscene", "1 bar (4 beats)"), 4.0),
        //: Beat-grid slice length
        entry(muse::qtrc("projectscene", "Half note"), 2.0),
        //: Beat-grid slice length
        entry(muse::qtrc("projectscene", "Quarter note (1 beat)"), 1.0),
        //: Beat-grid slice length
        entry(muse::qtrc("projectscene", "Eighth note"), 0.5),
        //: Beat-grid slice length
        entry(muse::qtrc("projectscene", "Sixteenth note"), 0.25),
    };
}

double SampleToInstrumentModel::gridBeats() const { return m_settings.gridBeats; }
void SampleToInstrumentModel::setGridBeats(double v) { change(m_settings.gridBeats, v); }
double SampleToInstrumentModel::sensitivity() const { return m_settings.sensitivity; }
void SampleToInstrumentModel::setSensitivity(double v) { change(m_settings.sensitivity, std::clamp(v, 0.0, 1.0)); }

QVariantList SampleToInstrumentModel::firstKeyOptions() const
{
    QVariantList result;
    for (int key = 0; key <= 120; key += 12) {
        result << entry(QString::fromStdString(midiNoteName(key)), key);
    }
    return result;
}

int SampleToInstrumentModel::firstKey() const { return m_settings.firstKey; }
void SampleToInstrumentModel::setFirstKey(int key) { change(m_settings.firstKey, std::clamp(key, 0, 127)); }

QVariantList SampleToInstrumentModel::sliceEndOptions() const
{
    return {
        //: Where a slice stops: where the next slice starts
        entry(muse::qtrc("projectscene", "Stop at the next slice"), static_cast<int>(SliceEnd::NextSlice)),
        //: Where a slice stops: it plays on to the end, so keys start the sound at different points
        entry(muse::qtrc("projectscene", "Play on to the end"), static_cast<int>(SliceEnd::EndOfSound)),
    };
}

int SampleToInstrumentModel::sliceEnd() const { return static_cast<int>(m_settings.sliceEnd); }
void SampleToInstrumentModel::setSliceEnd(int e) { change(m_settings.sliceEnd, static_cast<SliceEnd>(e)); }
bool SampleToInstrumentModel::oneShot() const { return m_settings.oneShot; }
void SampleToInstrumentModel::setOneShot(bool on) { change(m_settings.oneShot, on); }
bool SampleToInstrumentModel::normalize() const { return m_settings.normalize; }
void SampleToInstrumentModel::setNormalize(bool on) { change(m_settings.normalize, on); }
bool SampleToInstrumentModel::keepStereo() const { return m_settings.stereo; }
void SampleToInstrumentModel::setKeepStereo(bool on) { change(m_settings.stereo, on); }
double SampleToInstrumentModel::gainDb() const { return m_settings.gainDb; }
void SampleToInstrumentModel::setGainDb(double db) { change(m_settings.gainDb, std::clamp(db, MIN_GAIN_DB, MAX_GAIN_DB)); }
double SampleToInstrumentModel::minGainDb() const { return MIN_GAIN_DB; }
double SampleToInstrumentModel::maxGainDb() const { return MAX_GAIN_DB; }
double SampleToInstrumentModel::peakDb() const { return m_analysis.peakDb; }

QVariantList SampleToInstrumentModel::peaksFor(double start, double end, int buckets) const
{
    QVariantList result;
    if (!m_info.valid || !sampleInstruments() || end <= start) {
        return result;
    }
    for (const float v : sampleInstruments()->peaks(m_trackId, start, end, std::clamp(buckets, 1, 4096))) {
        result << v;
    }
    return result;
}

// ---- results

QVariantList SampleToInstrumentModel::sliceTimes() const
{
    QVariantList result;
    if (m_settings.mode == SampleMode::Sliced) {
        for (const double t : m_analysis.sliceTimes) {
            result << m_start + t;
        }
    }
    return result;
}

int SampleToInstrumentModel::lowKey() const
{
    return m_settings.mode == SampleMode::Sliced ? std::clamp(m_settings.firstKey, 0, 127) : 0;
}

int SampleToInstrumentModel::highKey() const
{
    if (m_settings.mode == SampleMode::Sliced) {
        const int n = std::max<int>(1, static_cast<int>(m_analysis.sliceTimes.size()));
        return std::clamp(m_settings.firstKey + n - 1, 0, 127);
    }
    return 127;
}

QString SampleToInstrumentModel::summary() const
{
    if (!m_info.valid) {
        return QString();
    }
    const QString length = seconds(m_end - m_start);
    if (m_settings.mode == SampleMode::Sliced) {
        const int n = static_cast<int>(m_analysis.sliceTimes.size());
        //: Sliced instrument summary; %1 = number of slices, %2/%3 = lowest/highest key, %4 = length of the sampled range
        return muse::qtrc("projectscene", "%1 slices on keys %2 to %3, from %4 of audio")
               .arg(n).arg(keyName(lowKey())).arg(keyName(highKey())).arg(length);
    }
    const int root = m_settings.rootKey >= 0 ? m_settings.rootKey : (m_analysis.detectedKey >= 0 ? m_analysis.detectedKey : 60);
    //: Pitched instrument summary; %1 = key that plays the sound at its own pitch, %2 = length of the sampled range
    return muse::qtrc("projectscene", "Every key plays the sound; %1 plays it at its own pitch. %2 of audio")
           .arg(keyName(root)).arg(length);
}

QString SampleToInstrumentModel::errorText() const { return m_error; }
bool SampleToInstrumentModel::previewing() const { return m_previewing; }
