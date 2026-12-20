/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "converttomidimodel.h"

#include <algorithm>
#include <cmath>

#include "framework/global/translation.h"

using namespace au::projectscene;
using namespace au::songtomidi;

namespace {
constexpr int PEAK_BUCKETS = 640;
constexpr double MIN_LENGTH = 0.1;

QVariantMap entry(const QString& text, const QVariant& value)
{
    return QVariantMap { { "text", text }, { "value", value } };
}

//! A first guess from what people call their tracks
Part partFromName(const QString& name)
{
    const auto has = [&name](std::initializer_list<const char*> words) {
        return std::any_of(words.begin(), words.end(), [&name](const char* w) { return name.contains(QLatin1String(w), Qt::CaseInsensitive); });
    };
    if (has({ "drum", "beat", "percussion", "breakbeat" })) {
        return Part::Drums;
    }
    if (has({ "bass", "808" })) {
        return Part::Bass;
    }
    if (has({ "chord", "pad", "piano", "keys", "guitar", "strings", "organ" })) {
        return Part::Chords;
    }
    return Part::Melody;
}
}

ConvertToMidiModel::ConvertToMidiModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

ConvertToMidiModel::~ConvertToMidiModel()
{
    cancel();
}

bool ConvertToMidiModel::hasClip() const
{
    return m_clipStart >= 0.0 && m_clipEnd > m_clipStart;
}

void ConvertToMidiModel::load(int trackId, double clipStart, double clipEnd)
{
    m_trackId = trackId;
    m_clipStart = clipStart;
    m_clipEnd = clipEnd;
    m_info = sampleInstruments() ? sampleInstruments()->sourceInfo(m_trackId) : miditrack::SampleSourceInfo {};

    if (audioToMidi()) {
        audioToMidi()->progressChanged().onReceive(this, [this](double progress) {
            m_progress = progress;
            emit progressChanged();
        });
        audioToMidi()->finished().onReceive(this, [this](const muse::Ret& ret) {
            m_running = false;
            m_error = ret ? QString() : QString::fromStdString(ret.text());
            emit stateChanged();
            if (ret) {
                emit converted();
            }
        });
    }

    if (!m_info.valid || m_info.trackEnd <= m_info.trackStart) {
        m_info.valid = false;
        //: "Convert to MIDI" dialog: the track isn't an audio track (or is empty)
        m_error = muse::qtrc("projectscene", "This track has no audio to convert.");
        emit loaded();
        emit stateChanged();
        return;
    }

    m_viewStart = m_info.trackStart;
    m_viewEnd = m_info.trackEnd;
    if (m_info.hasSelection) {
        m_viewStart = std::min(m_viewStart, m_info.selectionStart);
        m_viewEnd = std::max(m_viewEnd, m_info.selectionEnd);
    }
    m_peaks = peaksFor(m_viewStart, m_viewEnd, PEAK_BUCKETS);
    m_settings.part = partFromName(QString::fromStdString(m_info.trackName));
    m_tempo = m_info.tempo;

    if (hasClip()) {
        setRange(m_clipStart, m_clipEnd, FromClip);
    } else if (m_info.hasSelection) {
        setRange(m_info.selectionStart, m_info.selectionEnd, FromSelection);
    } else {
        setRange(m_info.trackStart, m_info.trackEnd, WholeTrack);
    }
    emit loaded();
    emit settingsChanged();
    emit stateChanged();
}

void ConvertToMidiModel::convert()
{
    if (!canConvert() || !audioToMidi()) {
        return;
    }
    TranscribeSettings settings = m_settings;
    settings.tempo = m_detectTempo ? 0.0 : m_tempo;
    m_progress = 0.0;
    emit progressChanged();
    const muse::Ret ret = audioToMidi()->start(m_trackId, m_start, m_end, settings);
    m_running = static_cast<bool>(ret);
    m_error = ret ? QString() : QString::fromStdString(ret.text());
    emit stateChanged();
}

void ConvertToMidiModel::cancel()
{
    if (!m_running) {
        return;
    }
    m_running = false;
    if (audioToMidi()) {
        audioToMidi()->cancel();
    }
    emit stateChanged();
}

QVariantList ConvertToMidiModel::peaksFor(double start, double end, int buckets) const
{
    QVariantList result;
    if (sampleInstruments() && m_info.valid) {
        for (const float v : sampleInstruments()->peaks(m_trackId, start, end, buckets)) {
            result << v;
        }
    }
    return result;
}

QString ConvertToMidiModel::trackName() const
{
    return QString::fromStdString(m_info.trackName);
}

double ConvertToMidiModel::viewStart() const
{
    return m_viewStart;
}

double ConvertToMidiModel::viewEnd() const
{
    return m_viewEnd;
}

QVariantList ConvertToMidiModel::peaks() const
{
    return m_peaks;
}

QVariantList ConvertToMidiModel::sourceOptions() const
{
    QVariantList options;
    if (hasClip()) {
        options << entry(muse::qtrc("projectscene", "This clip"), FromClip);
    }
    if (m_info.hasSelection) {
        options << entry(muse::qtrc("projectscene", "Selection"), FromSelection);
    }
    options << entry(muse::qtrc("projectscene", "Whole track"), WholeTrack) << entry(muse::qtrc("projectscene", "Custom"), Custom);
    return options;
}

int ConvertToMidiModel::source() const
{
    return m_source;
}

void ConvertToMidiModel::setSource(int source)
{
    switch (source) {
    case FromClip: setRange(m_clipStart, m_clipEnd, source);
        break;
    case FromSelection: setRange(m_info.selectionStart, m_info.selectionEnd, source);
        break;
    case WholeTrack: setRange(m_info.trackStart, m_info.trackEnd, source);
        break;
    default: setRange(m_start, m_end, Custom);
    }
}

void ConvertToMidiModel::setRange(double start, double end, int source)
{
    m_start = std::clamp(start, m_viewStart, std::max(m_viewStart, m_viewEnd - MIN_LENGTH));
    m_end = std::clamp(end, m_start + MIN_LENGTH, std::max(m_start + MIN_LENGTH, m_viewEnd));
    m_end = std::min(m_end, m_start + MAX_CONVERT_SECONDS);
    m_source = source;
    emit rangeChanged();
}

double ConvertToMidiModel::rangeStart() const
{
    return m_start;
}

void ConvertToMidiModel::setRangeStart(double t)
{
    if (std::abs(t - m_start) > 1e-9) {
        setRange(std::min(t, m_end - MIN_LENGTH), m_end, Custom);
    }
}

double ConvertToMidiModel::rangeEnd() const
{
    return m_end;
}

void ConvertToMidiModel::setRangeEnd(double t)
{
    if (std::abs(t - m_end) > 1e-9) {
        setRange(m_start, t, Custom);
    }
}

int ConvertToMidiModel::maxMinutes() const
{
    return static_cast<int>(MAX_CONVERT_SECONDS / 60.0);
}

QVariantList ConvertToMidiModel::partOptions() const
{
    return {
        //: "Convert to MIDI" dialog: what the audio holds
        entry(muse::qtrc("projectscene", "Melody"), static_cast<int>(Part::Melody)),
        //: "Convert to MIDI" dialog: what the audio holds
        entry(muse::qtrc("projectscene", "Bass"), static_cast<int>(Part::Bass)),
        //: "Convert to MIDI" dialog: what the audio holds
        entry(muse::qtrc("projectscene", "Chords"), static_cast<int>(Part::Chords)),
        //: "Convert to MIDI" dialog: what the audio holds
        entry(muse::qtrc("projectscene", "Drums"), static_cast<int>(Part::Drums)),
    };
}

int ConvertToMidiModel::part() const
{
    return static_cast<int>(m_settings.part);
}

void ConvertToMidiModel::setPart(int part)
{
    if (part != this->part()) {
        m_settings.part = static_cast<Part>(std::clamp(part, 0, 3));
        emit settingsChanged();
    }
}

QString ConvertToMidiModel::partHint() const
{
    switch (m_settings.part) {
    case Part::Bass:
        return muse::qtrc("projectscene", "One low note at a time, like a bass guitar or synth bass.");
    case Part::Chords:
        return muse::qtrc("projectscene", "Several notes at once, like piano or guitar. The hardest to get right: expect to fix some notes.");
    case Part::Drums:
        return muse::qtrc("projectscene", "Kick, snare and hi-hat hits. Toms and cymbals become the nearest of those, or are left out.");
    default:
        return muse::qtrc("projectscene", "One note at a time, like singing, a solo or a synth lead.");
    }
}

QVariantList ConvertToMidiModel::timingOptions() const
{
    return {
        //: "Convert to MIDI" dialog: notes are put on sixteenth notes of the beat heard in the audio
        entry(muse::qtrc("projectscene", "On the audio's beat"), static_cast<int>(Timing::AudioBeat)),
        //: "Convert to MIDI" dialog: notes are put on sixteenth notes of the project
        entry(muse::qtrc("projectscene", "On the project's beat"), static_cast<int>(Timing::ProjectBeat)),
        //: "Convert to MIDI" dialog: notes stay exactly where they were played
        entry(muse::qtrc("projectscene", "As played"), static_cast<int>(Timing::AsPlayed)),
    };
}

int ConvertToMidiModel::timing() const
{
    return static_cast<int>(m_settings.timing);
}

void ConvertToMidiModel::setTiming(int timing)
{
    if (timing != this->timing()) {
        m_settings.timing = static_cast<Timing>(std::clamp(timing, 0, 2));
        emit settingsChanged();
    }
}

QString ConvertToMidiModel::timingHint() const
{
    switch (m_settings.timing) {
    case Timing::ProjectBeat:
        //: %1 is the project's tempo
        return muse::qtrc("projectscene", "Notes land on the project's sixteenth notes. Pick this when the audio was recorded to the project's tempo (%1 BPM).")
               .arg(QString::number(std::round(m_info.tempo * 100.0) / 100.0));
    case Timing::AsPlayed:
        return muse::qtrc("projectscene", "Notes stay where they were heard. You can quantize them later from the MIDI track's menu.");
    default:
        return muse::qtrc("projectscene", "Notes land on sixteenth notes of the tempo heard in the audio, so they line up with it.");
    }
}

bool ConvertToMidiModel::detectTempo() const
{
    return m_detectTempo;
}

void ConvertToMidiModel::setDetectTempo(bool on)
{
    if (on != m_detectTempo) {
        m_detectTempo = on;
        emit settingsChanged();
    }
}

double ConvertToMidiModel::tempo() const
{
    return m_tempo;
}

void ConvertToMidiModel::setTempo(double tempo)
{
    if (std::abs(tempo - m_tempo) > 1e-9) {
        m_tempo = std::clamp(tempo, 30.0, 300.0);
        emit settingsChanged();
    }
}

int ConvertToMidiModel::sensitivity() const
{
    return static_cast<int>(std::lround(m_settings.sensitivity * 100.0));
}

void ConvertToMidiModel::setSensitivity(int percent)
{
    if (percent != sensitivity()) {
        m_settings.sensitivity = std::clamp(percent, 0, 100) / 100.0;
        emit settingsChanged();
    }
}

bool ConvertToMidiModel::canConvert() const
{
    return m_info.valid && !m_running;
}

bool ConvertToMidiModel::running() const
{
    return m_running;
}

double ConvertToMidiModel::progress() const
{
    return m_progress;
}

QString ConvertToMidiModel::errorText() const
{
    return m_error;
}
