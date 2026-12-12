/*
* Audacity: A Digital Audio Editor
*
* daw/main: the "Create random song" panel (ADR-0023)
*/
#include "randomsongmodel.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "framework/global/translation.h"

#include "songgen/songgentypes.h"
#include "songgen/songplanner.h"

using namespace au::projectscene;
using namespace au::songgen;

namespace {
QVariantMap entry(const QString& text, const QVariant& value)
{
    return QVariantMap { { "text", text }, { "value", value } };
}

QString q(const std::string& s)
{
    return QString::fromStdString(s);
}

QString duration(double seconds)
{
    const int total = static_cast<int>(std::lround(seconds));
    return QString("%1:%2").arg(total / 60).arg(total % 60, 2, 10, QChar('0'));
}

//! The options of the last time the panel was used (while the app runs)
std::optional<SongOptions>& rememberedOptions()
{
    static std::optional<SongOptions> options;
    return options;
}
}

RandomSongModel::RandomSongModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    m_planTimer.setSingleShot(true);
    m_planTimer.setInterval(0);
    connect(&m_planTimer, &QTimer::timeout, this, &RandomSongModel::replan);
}

void RandomSongModel::load()
{
    if (!songGenerator()) {
        return;
    }
    m_genres = songGenerator()->genres();
    emit genresChanged();

    if (rememberedOptions()) {
        m_options = *rememberedOptions();
    }
    // Into a project with tracks the song fits their tempo and key; an empty one gets the song's
    m_options.useProjectMusic = songGenerator()->projectMusic().hasTracks;
    m_options.seed = songGenerator()->newSeed();
    emit optionsChanged();

    songGenerator()->lastChanged().onNotify(this, [this]() { emit lastChanged(); });
    emit lastChanged();
    replan();
}

template<typename T>
void RandomSongModel::change(T& field, const T& value)
{
    if (field == value) {
        return;
    }
    field = value;
    emit optionsChanged();
    schedulePlan();
}

void RandomSongModel::schedulePlan()
{
    rememberedOptions() = m_options;
    m_planTimer.start();
}

void RandomSongModel::replan()
{
    if (!songGenerator()) {
        return;
    }
    m_plan = songGenerator()->plan(m_options);
    emit planChanged();
}

void RandomSongModel::setStatus(const QString& status)
{
    if (m_status != status) {
        m_status = status;
        emit statusChanged();
    }
}

void RandomSongModel::reroll()
{
    if (songGenerator()) {
        change(m_options.seed, songGenerator()->newSeed());
    }
}

void RandomSongModel::surprise()
{
    if (!songGenerator()) {
        return;
    }
    SongOptions o = randomOptions(songGenerator()->newSeed(), m_genres);
    // What the panel is set to about the project stays
    o.useProjectMusic = m_options.useProjectMusic;
    o.startAtPlayPosition = m_options.startAtPlayPosition;
    o.sectionLabels = m_options.sectionLabels;
    o.humanize = m_options.humanize;
    o.fades = m_options.fades;
    m_options = o;
    emit optionsChanged();
    schedulePlan();
}

void RandomSongModel::resetOptions()
{
    SongOptions o;
    o.useProjectMusic = m_options.useProjectMusic;
    o.seed = m_options.seed;
    m_options = o;
    emit optionsChanged();
    schedulePlan();
}

void RandomSongModel::togglePart(int part)
{
    if (part < 0 || part >= static_cast<int>(Part::Count)) {
        return;
    }
    change(m_options.parts, m_options.parts ^ (1u << part));
}

bool RandomSongModel::create()
{
    if (!songGenerator()) {
        return false;
    }
    if (m_planTimer.isActive()) {
        m_planTimer.stop();
        replan();
    }
    const bool replacing = m_replaceLast && songGenerator()->canReplaceLast();
    const muse::Ret ret = songGenerator()->create(m_plan, m_options, replacing);
    if (!ret) {
        setStatus(q(ret.text().empty() ? muse::trc("songgen", "Couldn't make the song.") : ret.text()));
        return false;
    }
    //: Random song panel; %1 is the song's title, %2 how many tracks it has
    const QString done = replacing ? muse::qtrc("projectscene", "Replaced the last song with “%1” (%2 tracks). Undo gets the old one back.")
                         //: Random song panel; %1 is the song's title, %2 how many tracks it has
                         : muse::qtrc("projectscene", "Added “%1” (%2 tracks). Undo takes it away again.");
    setStatus(done.arg(q(m_plan.title)).arg(m_plan.tracks.size()));
    replan(); // the project changed (tempo, key, tracks)
    return true;
}

bool RandomSongModel::trueRandom()
{
    if (!songGenerator()) {
        return false;
    }
    const muse::Ret ret = songGenerator()->createTrueRandom();
    if (ret) {
        //: Random song panel; %1 is the title of the song that was made with everything random
        setStatus(muse::qtrc("projectscene", "Added “%1”, completely at random.").arg(q(songGenerator()->lastTitle())));
        replan();
    }
    return ret;
}

// ---- choices

QVariantList RandomSongModel::genreOptions() const
{
    QVariantList result;
    //: Random song genre: let the dice choose
    result << entry(muse::qtrc("projectscene", "Any genre"), QString());
    for (const std::string& g : m_genres) {
        result << entry(q(g), q(g));
    }
    return result;
}

QVariantList RandomSongModel::blendOptions() const
{
    QVariantList result;
    //: Random song: don't mix in a second genre
    result << entry(muse::qtrc("projectscene", "No blend"), QString());
    //: Random song: mix in a second genre picked at random
    result << entry(muse::qtrc("projectscene", "A random genre"), QStringLiteral("*"));
    for (const std::string& g : m_genres) {
        result << entry(q(g), q(g));
    }
    return result;
}

QVariantList RandomSongModel::moodOptions() const
{
    QVariantList result;
    for (int m = 0; m <= static_cast<int>(Mood::Energetic); ++m) {
        result << entry(q(moodName(static_cast<Mood>(m))), m);
    }
    return result;
}

QVariantList RandomSongModel::formOptions() const
{
    QVariantList result;
    for (int f = 0; f <= static_cast<int>(SongForm::Loop); ++f) {
        result << entry(q(formName(static_cast<SongForm>(f))), f);
    }
    return result;
}

QVariantList RandomSongModel::lengthOptions() const
{
    QVariantList result;
    for (int l = 0; l <= static_cast<int>(SongLength::Long); ++l) {
        result << entry(q(lengthName(static_cast<SongLength>(l))), l);
    }
    return result;
}

QVariantList RandomSongModel::soundOptions() const
{
    QVariantList result;
    for (int s = 0; s <= static_cast<int>(SoundStyle::Wild); ++s) {
        result << entry(q(soundStyleName(static_cast<SoundStyle>(s))), s);
    }
    return result;
}

QVariantList RandomSongModel::keyOptions() const
{
    QVariantList result;
    //: Random song key: pick one (minor or major to suit the mood)
    result << entry(muse::qtrc("projectscene", "Pick one"), -2);
    //: Random song key: the project's key
    result << entry(muse::qtrc("projectscene", "The project's key"), -1);
    for (int minor = 0; minor < 2; ++minor) {
        for (int tonic = 0; tonic < 12; ++tonic) {
            result << entry(q(keyName(tonic, minor != 0)), tonic + 12 * minor);
        }
    }
    return result;
}

QVariantList RandomSongModel::trackCountOptions() const
{
    QVariantList result;
    //: Random song: how many tracks; let it choose
    result << entry(muse::qtrc("projectscene", "As many as it likes"), 0);
    for (int n = 1; n <= 12; ++n) {
        //: Random song: number of tracks
        result << entry(muse::qtrc("projectscene", "%n track(s)", nullptr, n), n);
    }
    return result;
}

QVariantList RandomSongModel::partOptions() const
{
    QVariantList result;
    for (int p = 0; p < static_cast<int>(Part::Count); ++p) {
        result << entry(q(partName(static_cast<Part>(p))), p);
    }
    return result;
}

// ---- options

QString RandomSongModel::genre() const { return q(m_options.genre); }
void RandomSongModel::setGenre(const QString& v) { change(m_options.genre, v.toStdString()); }
QString RandomSongModel::blendGenre() const { return q(m_options.blendGenre); }
void RandomSongModel::setBlendGenre(const QString& v) { change(m_options.blendGenre, v.toStdString()); }
int RandomSongModel::mood() const { return static_cast<int>(m_options.mood); }
void RandomSongModel::setMood(int v) { change(m_options.mood, static_cast<Mood>(std::clamp(v, 0, 6))); }
int RandomSongModel::form() const { return static_cast<int>(m_options.form); }
void RandomSongModel::setForm(int v) { change(m_options.form, static_cast<SongForm>(std::clamp(v, 0, 7))); }
int RandomSongModel::length() const { return static_cast<int>(m_options.length); }
void RandomSongModel::setLength(int v) { change(m_options.length, static_cast<SongLength>(std::clamp(v, 0, 2))); }
int RandomSongModel::sounds() const { return static_cast<int>(m_options.sounds); }
void RandomSongModel::setSounds(int v) { change(m_options.sounds, static_cast<SoundStyle>(std::clamp(v, 0, 2))); }

int RandomSongModel::key() const
{
    switch (m_options.key) {
    case KeyChoice::Auto: return -2;
    case KeyChoice::Project: return -1;
    case KeyChoice::Fixed: break;
    }
    return m_options.keyTonic + (m_options.keyMinor ? 12 : 0);
}

void RandomSongModel::setKey(int v)
{
    if (v == key()) {
        return;
    }
    if (v <= -2) {
        m_options.key = KeyChoice::Auto;
    } else if (v == -1) {
        m_options.key = KeyChoice::Project;
    } else {
        m_options.key = KeyChoice::Fixed;
        m_options.keyTonic = std::clamp(v, 0, 23) % 12;
        m_options.keyMinor = v >= 12;
    }
    emit optionsChanged();
    schedulePlan();
}

int RandomSongModel::tempo() const { return static_cast<int>(std::lround(m_options.tempo)); }
void RandomSongModel::setTempo(int v) { change(m_options.tempo, v <= 0 ? 0.0 : std::clamp(static_cast<double>(v), 30.0, 300.0)); }
int RandomSongModel::trackCount() const { return m_options.trackCount; }
void RandomSongModel::setTrackCount(int v) { change(m_options.trackCount, std::clamp(v, 0, 12)); }
int RandomSongModel::parts() const { return static_cast<int>(m_options.parts); }
void RandomSongModel::setParts(int v) { change(m_options.parts, static_cast<unsigned>(v) & ALL_PARTS); }
bool RandomSongModel::humanize() const { return m_options.humanize; }
void RandomSongModel::setHumanize(bool v) { change(m_options.humanize, v); }
bool RandomSongModel::fades() const { return m_options.fades; }
void RandomSongModel::setFades(bool v) { change(m_options.fades, v); }
bool RandomSongModel::sectionLabels() const { return m_options.sectionLabels; }
void RandomSongModel::setSectionLabels(bool v) { change(m_options.sectionLabels, v); }
bool RandomSongModel::useProjectMusic() const { return m_options.useProjectMusic; }
void RandomSongModel::setUseProjectMusic(bool v) { change(m_options.useProjectMusic, v); }
bool RandomSongModel::startAtPlayPosition() const { return m_options.startAtPlayPosition; }
void RandomSongModel::setStartAtPlayPosition(bool v) { change(m_options.startAtPlayPosition, v); }
int RandomSongModel::seed() const { return static_cast<int>(m_options.seed); }
void RandomSongModel::setSeed(int v) { change(m_options.seed, static_cast<uint64_t>(std::max(1, v))); }

bool RandomSongModel::replaceLast() const { return m_replaceLast; }

void RandomSongModel::setReplaceLast(bool v)
{
    if (m_replaceLast != v) {
        m_replaceLast = v;
        emit optionsChanged();
    }
}

bool RandomSongModel::canReplaceLast() const
{
    return songGenerator() && songGenerator()->canReplaceLast();
}

QString RandomSongModel::lastTitle() const
{
    return songGenerator() ? q(songGenerator()->lastTitle()) : QString();
}

QString RandomSongModel::projectSummary() const
{
    if (!songGenerator()) {
        return {};
    }
    const ProjectMusic m = songGenerator()->projectMusic();
    //: Random song panel: the project's tempo, key and time signature, e.g. "120 BPM · C major · 4/4"
    return muse::qtrc("projectscene", "%1 BPM").arg(std::lround(m.tempo)) + " · " + q(keyName(m.keyTonic, m.keyMinor))
           + " · " + QString("%1/%2").arg(m.beatsPerBar).arg(m.beatUnit);
}

// ---- the plan

bool RandomSongModel::planOk() const { return m_plan.ok; }
QString RandomSongModel::planError() const { return q(m_plan.error); }
QString RandomSongModel::title() const { return q(m_plan.title); }
int RandomSongModel::totalBars() const { return m_plan.totalBars(); }
QString RandomSongModel::status() const { return m_status; }

QString RandomSongModel::summary() const
{
    if (!m_plan.ok) {
        return {};
    }
    QString genre = q(m_plan.genre);
    if (!m_plan.blendGenre.empty()) {
        genre += " × " + q(m_plan.blendGenre);
    }
    QStringList parts { genre,
                        muse::qtrc("projectscene", "%1 BPM").arg(std::lround(m_plan.tempo)),
                        q(keyName(m_plan.keyTonic, m_plan.keyMinor)),
                        QString("%1/%2").arg(m_plan.beatsPerBar).arg(m_plan.beatUnit),
                        duration(m_plan.seconds()),
                        //: Random song: number of tracks in the song
                        muse::qtrc("projectscene", "%n track(s)", nullptr, static_cast<int>(m_plan.tracks.size())) };
    return parts.join(" · ");
}

QString RandomSongModel::details() const
{
    if (!m_plan.ok) {
        return {};
    }
    QStringList lines;
    lines << q(formName(m_plan.form)) + (m_plan.mood != Mood::Any ? ", " + q(moodName(m_plan.mood)).toLower() : QString());
    if (m_plan.setTempo && m_plan.setKey) {
        lines << muse::qtrc("projectscene", "Sets the project's tempo and key");
    } else if (m_plan.setTempo) {
        lines << muse::qtrc("projectscene", "Sets the project's tempo");
    } else if (m_plan.setKey) {
        lines << muse::qtrc("projectscene", "Keeps the project's tempo, sets its key");
    } else {
        lines << muse::qtrc("projectscene", "Keeps the project's tempo and key");
    }
    if (m_plan.loops) {
        lines << muse::qtrc("projectscene", "Loops with no ending");
    }
    //: Random song panel: the number that makes this exact song again
    lines << muse::qtrc("projectscene", "Seed %1").arg(m_plan.seed);
    return lines.join(" · ");
}

QVariantList RandomSongModel::sections() const
{
    QVariantList result;
    for (const PlanSection& s : m_plan.sections) {
        QVariantMap m;
        m["name"] = q(sectionLabel(m_plan, s));
        m["startBar"] = s.startBar;
        m["bars"] = s.bars;
        m["energy"] = s.energy;
        result << m;
    }
    return result;
}

QVariantList RandomSongModel::tracks() const
{
    QVariantList result;
    for (const PlanTrack& t : m_plan.tracks) {
        QVariantMap m;
        m["name"] = q(partName(t.part));
        m["fullName"] = q(t.name);
        m["instrument"] = q(t.instrumentName);
        m["part"] = static_cast<int>(t.part);
        m["genre"] = q(t.genre);
        QVariantList clips;
        for (const PlanClip& c : t.clips) {
            QVariantMap cm;
            cm["startBar"] = c.startBar;
            cm["bars"] = c.bars;
            cm["fill"] = c.fill;
            cm["energy"] = c.section < m_plan.sections.size() ? m_plan.sections[c.section].energy : 0.5;
            cm["pattern"] = q(c.label);
            cm["fadeIn"] = c.fadeInBars;
            cm["fadeOut"] = c.fadeOutBars;
            clips << cm;
        }
        m["clips"] = clips;
        result << m;
    }
    return result;
}
