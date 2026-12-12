/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "au3sampleinstruments.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include <QCoreApplication>
#include <QStandardPaths>

#include "framework/global/log.h"
#include "framework/global/translation.h"

#include "au3-note-track/MidiTrackSound.h"
#include "au3-note-track/NoteTrack.h"
#include "au3-note-track/NoteTrackSynth.h"
#include "au3-project/Project.h"
#include "au3-wave-track/WaveTrack.h"

#include "au3wrap/internal/domaccessor.h"
#include "au3wrap/internal/domconverter.h"
#include "au3wrap/internal/wxtypes_convert.h"

#include "../midilivemonitor.h"
#include "samplesource.h"

using namespace au::miditrack;
using namespace au::au3;

namespace {
//! Longest range the waveform view reads, so a very long track doesn't stall the dialog
constexpr double MAX_PEAKS_SECONDS = 30.0 * 60.0;

const WaveTrack* findWaveTrack(const au::context::IGlobalContext* context, au::trackedit::TrackId trackId)
{
    const auto project = context ? context->currentProject() : nullptr;
    if (!project) {
        return nullptr;
    }
    const auto* au3Project = reinterpret_cast<const AudacityProject*>(project->au3ProjectPtr());
    return DomAccessor::findWaveTrack(*au3Project, Au3TrackId(trackId));
}

//! Reads [first, first + count) of every channel, in blocks, calling `use(channel, offset, block, n)`
template<typename Use>
void readBlocks(const WaveTrack& track, sampleCount first, size_t count, Use use)
{
    constexpr size_t BLOCK = 65536;
    std::vector<float> block(BLOCK);
    for (size_t ch = 0; ch < track.NChannels(); ++ch) {
        for (size_t done = 0; done < count; done += BLOCK) {
            const size_t n = std::min(BLOCK, count - done);
            float* buffers[] = { block.data() };
            track.GetFloats(ch, 1, buffers, first + done, n, false, FillFormat::fillZero, false);
            use(ch, done, block.data(), n);
        }
    }
}
}

Au3SampleInstruments::~Au3SampleInstruments()
{
    removePreviewFile();
}

SampleSourceInfo Au3SampleInstruments::sourceInfo(trackedit::TrackId trackId) const
{
    SampleSourceInfo info;
    if (trackId == SAVED_INSTRUMENT_SOURCE) {
        if (m_savedAudio.frames() == 0) {
            return info;
        }
        info.valid = true;
        info.trackName = m_savedName;
        info.rate = m_savedAudio.rate;
        info.channels = static_cast<int>(m_savedAudio.channels.size());
        info.trackEnd = m_savedAudio.seconds();
        if (const auto project = globalContext()->currentTrackeditProject()) {
            const double tempo = project->timeSignature().tempo;
            info.tempo = tempo > 0 ? tempo : 120.0;
        }
        return info;
    }
    const WaveTrack* track = findWaveTrack(globalContext().get(), trackId);
    if (!track) {
        return info;
    }
    info.valid = true;
    info.trackName = au3::wxToStdString(track->GetName());
    info.rate = track->GetRate();
    info.channels = static_cast<int>(track->NChannels());
    info.trackStart = track->GetStartTime();
    info.trackEnd = track->GetEndTime();

    if (selectionController()) {
        const auto selected = selectionController()->selectedTracks();
        const double s = selectionController()->dataSelectedStartTime();
        const double e = selectionController()->dataSelectedEndTime();
        if (std::find(selected.begin(), selected.end(), trackId) != selected.end() && e > s + 1e-6) {
            info.hasSelection = true;
            info.selectionStart = s;
            info.selectionEnd = e;
        }
    }
    if (const auto project = globalContext()->currentTrackeditProject()) {
        const double tempo = project->timeSignature().tempo;
        info.tempo = tempo > 0 ? tempo : 120.0;
    }
    return info;
}

sampler::SampleAudio Au3SampleInstruments::readAudio(trackedit::TrackId trackId, double start, double end) const
{
    sampler::SampleAudio audio;
    if (trackId == SAVED_INSTRUMENT_SOURCE) {
        const size_t total = m_savedAudio.frames();
        const double rate = m_savedAudio.rate;
        end = std::min(end, start + MAX_SAMPLE_SECONDS);
        const size_t first = std::min(total, static_cast<size_t>(std::max(0.0, start) * rate + 0.5));
        const size_t last = std::min(total, static_cast<size_t>(std::max(0.0, end) * rate + 0.5));
        audio.rate = rate;
        for (const auto& ch : m_savedAudio.channels) {
            audio.channels.emplace_back(ch.begin() + static_cast<long>(first), ch.begin() + static_cast<long>(std::max(first, last)));
        }
        return audio;
    }
    const WaveTrack* track = findWaveTrack(globalContext().get(), trackId);
    if (!track || end <= start) {
        return audio;
    }
    end = std::min(end, start + MAX_SAMPLE_SECONDS);
    audio.rate = track->GetRate();
    const sampleCount first = track->TimeToLongSamples(start);
    const size_t count = static_cast<size_t>((track->TimeToLongSamples(end) - first).as_long_long());
    audio.channels.assign(track->NChannels(), std::vector<float>(count, 0.0f));
    readBlocks(*track, first, count, [&](size_t ch, size_t offset, const float* data, size_t n) {
        std::copy(data, data + n, audio.channels[ch].begin() + static_cast<long>(offset));
    });
    return audio;
}

std::vector<float> Au3SampleInstruments::peaks(trackedit::TrackId trackId, double start, double end, int buckets) const
{
    if (trackId == SAVED_INSTRUMENT_SOURCE) {
        std::vector<float> result(static_cast<size_t>(std::max(0, buckets)) * 2, 0.0f);
        const sampler::SampleAudio audio = readAudio(trackId, start, end);
        const size_t count = audio.frames();
        if (count == 0 || buckets <= 0) {
            return result;
        }
        for (const auto& ch : audio.channels) {
            for (size_t i = 0; i < count; ++i) {
                const size_t b = std::min(static_cast<size_t>(buckets) - 1, i * static_cast<size_t>(buckets) / count);
                result[b * 2] = std::min(result[b * 2], ch[i]);
                result[b * 2 + 1] = std::max(result[b * 2 + 1], ch[i]);
            }
        }
        return result;
    }
    const WaveTrack* track = findWaveTrack(globalContext().get(), trackId);
    if (!track || end <= start || buckets <= 0) {
        return {};
    }
    end = std::min(end, start + MAX_PEAKS_SECONDS);
    const sampleCount first = track->TimeToLongSamples(start);
    const size_t count = static_cast<size_t>((track->TimeToLongSamples(end) - first).as_long_long());
    std::vector<float> result(static_cast<size_t>(buckets) * 2, 0.0f);
    if (count == 0) {
        return result;
    }
    // Mix the channels per bucket by taking the widest extent of any channel
    readBlocks(*track, first, count, [&](size_t, size_t offset, const float* data, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            const size_t b = std::min(static_cast<size_t>(buckets) - 1, (offset + i) * static_cast<size_t>(buckets) / count);
            result[b * 2] = std::min(result[b * 2], data[i]);
            result[b * 2 + 1] = std::max(result[b * 2 + 1], data[i]);
        }
    });
    return result;
}

SampleAnalysis Au3SampleInstruments::analyze(trackedit::TrackId trackId, double start, double end,
                                             const SampleInstrumentSettings& settings) const
{
    SampleAnalysis analysis;
    const sampler::SampleAudio audio = readAudio(trackId, start, end);
    if (audio.frames() == 0) {
        return analysis;
    }
    if (const auto hz = sampler::detectPitch(sampler::mixToMono(audio), audio.rate)) {
        analysis.detectedKey = sampler::frequencyToKey(*hz);
    }
    analysis.peakDb = sampler::peakDb(sampler::prepareAudio(audio, settings));
    if (settings.mode == SampleMode::Sliced) {
        for (const size_t frame : sampler::sliceStarts(audio, settings)) {
            analysis.sliceTimes.push_back(static_cast<double>(frame) / audio.rate);
        }
    }
    return analysis;
}

muse::Ret Au3SampleInstruments::startPreview(trackedit::TrackId trackId, double start, double end,
                                             const SampleInstrumentSettings& settings)
{
    const sampler::BuildResult built = sampler::buildInstrument(readAudio(trackId, start, end), settings);
    if (built.sf2.empty()) {
        return muse::make_ret(muse::Ret::Code::UnknownError, built.error);
    }
    // A new file each time: the synth reloads a SoundFont only when its path changes
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const std::string path = (dir + QString("/audacity-sample-preview-%1-%2.sf2")
                              .arg(QCoreApplication::applicationPid()).arg(++m_previewCounter)).toStdString();
    {
        std::ofstream f(std::filesystem::u8path(path), std::ios::binary);
        f.write(reinterpret_cast<const char*>(built.sf2.data()), static_cast<std::streamsize>(built.sf2.size()));
        if (!f) {
            return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The preview could not be written."));
        }
    }
    const bool ok = m_liveMonitor && m_liveMonitor->setPreviewSound(path);
    removePreviewFile();
    m_previewFile = path;
    if (!ok) {
        return muse::make_ret(muse::Ret::Code::UnknownError, muse::trc("miditrack", "The preview could not be played."));
    }
    return muse::make_ok();
}

void Au3SampleInstruments::previewNote(int key, bool on)
{
    if (m_previewFile.empty()) {
        return;
    }
    if (on) {
        notetracksynth::LiveSynth::Get().NoteOn(std::clamp(key, 0, 127), 100);
    } else {
        notetracksynth::LiveSynth::Get().NoteOff(std::clamp(key, 0, 127));
    }
}

void Au3SampleInstruments::stopPreview()
{
    if (m_liveMonitor) {
        m_liveMonitor->setPreviewSound(std::string());
    }
    removePreviewFile();
}

void Au3SampleInstruments::removePreviewFile()
{
    if (!m_previewFile.empty()) {
        std::error_code ec;
        std::filesystem::remove(std::filesystem::u8path(m_previewFile), ec); // FluidSynth has read it into memory
        m_previewFile.clear();
    }
}

muse::RetVal<std::string> Au3SampleInstruments::createInstrument(trackedit::TrackId trackId, double start, double end,
                                                                 const SampleInstrumentSettings& settings, bool newMidiTrack)
{
    stopPreview();

    const sampler::SampleAudio source = readAudio(trackId, start, end);
    const sampler::BuildResult built = sampler::buildInstrument(source, settings);
    if (built.sf2.empty()) {
        return muse::make_ret(muse::Ret::Code::UnknownError,
                              built.error.empty() ? muse::trc("miditrack", "The instrument could not be made.") : built.error);
    }
    if (!midiLibrary()) {
        return muse::make_ret(muse::Ret::Code::InternalError);
    }
    // Keep what it was made from, so it can be edited later (the range only, before normalizing)
    SampledInstrumentFiles files;
    files.sf2 = built.sf2;
    files.sourceWav = sampler::encodeWav(source);
    files.settingsJson = sampler::settingsToJson(settings);

    const bool editing = trackId == SAVED_INSTRUMENT_SOURCE;
    const muse::RetVal<std::string> saved = midiLibrary()->saveSampledInstrument(settings.category, settings.name, files,
                                                                                 editing ? m_savedPath : std::string());
    if (editing && saved.ret) {
        m_savedPath = saved.val;
    }
    if (!saved.ret || !newMidiTrack || editing) {
        return saved;
    }

    const auto project = globalContext()->currentProject();
    const auto trackeditProject = globalContext()->currentTrackeditProject();
    if (!project || !trackeditProject) {
        return saved;
    }
    auto* au3Project = reinterpret_cast<AudacityProject*>(project->au3ProjectPtr());
    NoteTrack* track = NoteTrack::New(*au3Project);
    if (!track) {
        return saved;
    }
    const auto instrument = midiLibrary()->sampledInstrument(saved.val);
    track->SetName(au3::wxFromString(muse::String::fromStdString(instrument ? instrument->name : settings.name)));
    MidiTrackSound::Get(*track).soundFont = midiLibrary()->storedNameFor(saved.val);
    MidiTrackSound::Get(*track).chosen = true;

    trackeditProject->notifyAboutTrackAdded(au3::DomConverter::track(track));
    const trackedit::TrackId newTrack = track->GetId();
    selectionController()->setSelectedTracks({ newTrack });
    trackNavigationController()->setFocus(trackedit::TrackFocus::track(newTrack));

    projectHistory()->pushHistoryState(muse::trc("miditrack", "Created a MIDI track from a sample"),
                                       //: Undo history entry name; shown after Undo and Redo in the Edit menu
                                       muse::trc("miditrack", "New sampled instrument track"));
    return saved;
}

muse::RetVal<SampleInstrumentSettings> Au3SampleInstruments::openSavedInstrument(const std::string& path)
{
    closeSavedInstrument();
    if (!midiLibrary()) {
        return muse::make_ret(muse::Ret::Code::InternalError);
    }
    const SampledInstrumentFiles files = midiLibrary()->sampledInstrumentSource(path);
    auto settings = sampler::settingsFromJson(files.settingsJson);
    sampler::SampleAudio audio = sampler::decodeWav(files.sourceWav);
    if (!settings || audio.frames() == 0) {
        //: Editing a sampled instrument made before its source audio was kept with it
        return muse::make_ret(muse::Ret::Code::UnknownError,
                              muse::trc("miditrack", "This instrument can't be edited: the audio it was made from wasn't saved with it."));
    }
    // It may have been renamed or moved since: the library knows its current name and folder
    if (const auto instrument = midiLibrary()->sampledInstrument(path)) {
        settings->name = instrument->name;
        settings->category = instrument->category;
    }
    m_savedPath = path;
    m_savedName = settings->name;
    m_savedAudio = std::move(audio);
    return muse::RetVal<SampleInstrumentSettings>::make_ok(*settings);
}

void Au3SampleInstruments::closeSavedInstrument()
{
    m_savedPath.clear();
    m_savedName.clear();
    m_savedAudio = {};
}
