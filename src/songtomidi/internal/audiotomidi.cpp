/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "audiotomidi.h"

#include <algorithm>
#include <cmath>
#include <mutex>

#include <QCoreApplication>
#include <QMetaObject>

#include "framework/global/log.h"
#include "framework/global/translation.h"

#include "au3-clip-processing/PlayableSequenceFactory.h"
#include "au3-project/Project.h"
#include "au3-wave-track/WaveTrack.h"

#include "au3wrap/internal/domaccessor.h"
#include "au3wrap/internal/wxtypes_convert.h"

#include "trackaudio.h"
#include "transcriber.h"

using namespace au::songtomidi;

namespace {
QString partName(Part part)
{
    switch (part) {
    //: Name of a new MIDI track made from audio: %1 is the audio track's name
    case Part::Bass: return muse::qtrc("songtomidi", "%1 bass");
    //: Name of a new MIDI track made from audio: %1 is the audio track's name
    case Part::Chords: return muse::qtrc("songtomidi", "%1 chords");
    //: Name of a new MIDI track made from audio: %1 is the audio track's name
    case Part::Drums: return muse::qtrc("songtomidi", "%1 drums");
    default: break;
    }
    //: Name of a new MIDI track made from audio: %1 is the audio track's name
    return muse::qtrc("songtomidi", "%1 melody");
}

//! A plain General MIDI sound that suits the part
au::miditrack::MidiTrackSoundInfo partSound(Part part)
{
    au::miditrack::MidiTrackSoundInfo sound;
    switch (part) {
    case Part::Bass: sound.program = 33; break;  // Fingered Bass
    case Part::Drums: sound.bank = 128; break;   // Standard kit
    default: break;                              // Grand Piano
    }
    return sound;
}
}

AudioToMidi::~AudioToMidi()
{
    cancel();
}

muse::Ret AudioToMidi::start(trackedit::TrackId trackId, double start, double end, TranscribeSettings settings)
{
    cancel();

    const auto project = globalContext()->currentProject();
    if (!project || !midiTrackNotes()) {
        return muse::make_ret(muse::Ret::Code::InternalError);
    }
    const auto* au3Project = reinterpret_cast<const AudacityProject*>(project->au3ProjectPtr());
    const WaveTrack* found = au3::DomAccessor::findWaveTrack(*au3Project, au3::Au3TrackId(trackId));
    end = std::min(end, start + MAX_CONVERT_SECONDS);
    if (!found || end <= start) {
        return muse::make_ret(muse::Ret::Code::UnknownError,
                              //: "Convert to MIDI" dialog: the track isn't an audio track, or nothing is selected
                              muse::trc("songtomidi", "There is no audio here to convert."));
    }

    if (!m_model) {
        m_model = std::make_shared<PitchModel>();
    }
    if (!m_model->isLoaded() && settings.part != Part::Drums) {
        const std::string path = (globalConfiguration()->appDataPath() + "/transcription/basic-pitch.weights").toStdString();
        if (!m_model->load(path)) {
            LOGE() << "can't read the note model: " << path;
            return muse::make_ret(muse::Ret::Code::UnknownError,
                                  //: "Convert to MIDI" dialog: a file that comes with the app is missing or damaged
                                  muse::trc("songtomidi", "The note recognition data is missing. Please reinstall the app."));
        }
    }

    const miditrack::BeatGrid grid = midiTrackNotes()->beatGrid();
    const double beat = 60.0 / std::max(1.0, grid.tempo);
    settings.projectTempo = grid.tempo;
    settings.projectOffset = std::ceil(start / beat - 1e-6) * beat - start;

    auto job = std::make_shared<Job>();
    job->trackName = au3::wxToStdString(found->GetName());
    job->start = start;
    job->end = end;
    job->settings = settings;
    m_job = job;

    const auto track = found->SharedPointer<const WaveTrack>();
    const std::shared_ptr<PlayableSequence> sequence = PlayableSequenceFactory::Create(*track, track->GetClipInterfaces());
    const std::shared_ptr<const PitchModel> model = m_model;
    // `this` is only used on the main thread, and only while the job isn't stopped: the destructor stops it
    m_worker = std::thread([this, job, track, sequence, model]() {
        try {
            constexpr double READING = 0.1;
            const double rate = std::clamp(track->GetRate(), 22050.0, 48000.0);
            const std::vector<float> audio = readTrackAudio(sequence, job->start, job->end, rate, job->stop);
            int lastPercent = -1;
            std::mutex progressMutex;
            job->result = transcribe(audio, rate, job->settings, *model, [&](double part) {
                const std::lock_guard<std::mutex> lock(progressMutex);
                const int percent = static_cast<int>((READING + (1.0 - READING) * part) * 100.0);
                if (percent > lastPercent) {
                    lastPercent = percent;
                    QMetaObject::invokeMethod(QCoreApplication::instance(), [this, job, percent]() {
                        if (!job->stop) {
                            m_progressChanged.send(percent / 100.0);
                        }
                    }, Qt::QueuedConnection);
                }
                return !job->stop.load();
            });
        } catch (const std::exception& e) {
            LOGE() << "audio to MIDI failed: " << e.what();
            job->readFailed = true;
        } catch (...) {
            LOGE() << "audio to MIDI failed while reading the audio";
            job->readFailed = true;
        }
        QMetaObject::invokeMethod(QCoreApplication::instance(), [this, job]() {
            if (!job->stop) {
                finish(job);
            }
        }, Qt::QueuedConnection);
    });
    return muse::make_ok();
}

void AudioToMidi::cancel()
{
    if (m_job) {
        m_job->stop = true;
        m_job.reset();
    }
    if (m_worker.joinable()) {
        m_worker.join();
    }
}

bool AudioToMidi::isRunning() const
{
    return m_job != nullptr;
}

muse::async::Channel<double> AudioToMidi::progressChanged() const
{
    return m_progressChanged;
}

muse::async::Channel<muse::Ret> AudioToMidi::finished() const
{
    return m_finished;
}

void AudioToMidi::finish(const std::shared_ptr<Job>& job)
{
    m_job.reset();
    if (m_worker.joinable()) {
        m_worker.join();
    }
    muse::Ret ret;
    if (job->readFailed) {
        ret = muse::make_ret(muse::Ret::Code::UnknownError,
                             //: "Convert to MIDI" dialog
                             muse::trc("songtomidi", "The audio couldn’t be read."));
    } else if (job->result.notes.empty()) {
        ret = muse::make_ret(muse::Ret::Code::UnknownError,
                             //: "Convert to MIDI" dialog
                             muse::trc("songtomidi", "No notes were found. Try another part, or a higher sensitivity."));
    } else {
        ret = addTrack(*job);
    }
    m_finished.send(ret);
}

muse::Ret AudioToMidi::addTrack(const Job& job)
{
    const Transcription& heard = job.result;
    LOGI() << heard.notes.size() << " notes, part " << static_cast<int>(job.settings.part) << ", tempo " << heard.tempo
           << (heard.clearBeat ? "" : " (no clear beat)");
    const QString name = partName(job.settings.part).arg(QString::fromStdString(job.trackName));

    miditrack::NewSongTrack track;
    track.name = name.toStdString();
    track.sound = partSound(job.settings.part);
    for (const HeardNote& n : heard.notes) {
        miditrack::MidiNote note;
        note.startTime = job.start + n.start;
        note.duration = n.duration;
        note.pitch = n.pitch;
        note.velocity = n.velocity;
        track.notes.push_back(note);
    }
    // One box over the converted range, so the notes can be moved, looped and trimmed together
    miditrack::MidiRegion region { job.start, job.end, job.end - job.start };
    region.name = track.name;
    track.regions.push_back(std::move(region));

    miditrack::NewSong song;
    song.tracks.push_back(std::move(track));
    const auto created = midiTrackNotes()->buildSong(song);
    if (!created.ret || created.val.empty()) {
        projectHistory()->rollbackState();
        return created.ret ? muse::make_ret(muse::Ret::Code::InternalError) : created.ret;
    }
    selectionController()->setSelectedTracks({ created.val.front() });
    trackNavigationController()->setFocus(trackedit::TrackFocus::track(created.val.front()));
    projectHistory()->pushHistoryState(muse::trc("songtomidi", "Converted audio to MIDI"),
                                       //: Undo history entry name; shown after Undo and Redo in the Edit menu
                                       muse::trc("songtomidi", "Convert to MIDI"));

    if (toastService()) {
        //: After converting audio to MIDI: how many notes were found
        QString text = muse::qtrc("songtomidi", "%n note(s) found", nullptr, static_cast<int>(heard.notes.size()));
        if (job.settings.timing == Timing::AudioBeat) {
            text += heard.clearBeat
                    //: Continues "88 notes found": the audio's tempo, e.g. "126 BPM"
                    ? muse::qtrc("songtomidi", ", at %1 BPM").arg(QString::number(std::round(heard.tempo * 100.0) / 100.0))
                    //: Continues "88 notes found"
                    : muse::qtrc("songtomidi", ". No steady beat was heard, so they keep the timing they were played with");
        }
        //: Message after converting audio to MIDI: %1 is the new track's name
        toastService()->showSuccess(muse::qtrc("songtomidi", "Added “%1”").arg(name).toStdString(), text.toStdString());
    }
    return muse::make_ok();
}
