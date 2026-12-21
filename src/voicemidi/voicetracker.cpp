/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030)
*/
#include "voicetracker.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace au::voicemidi;

namespace {
constexpr double PI = 3.14159265358979323846;

// Frames of 4 ms (how many frames start or move a note depends on the sensitivity: tuningFor)
constexpr int RELEASE_FRAMES = 10;     // 40 ms without a clear pitch stops it
constexpr int RESTRIKE_MIN_FRAMES = 20; // a note must have sounded 80 ms before it is struck again
constexpr double RESTRIKE_RISE_DB = 12.0;
constexpr double YIN_THRESHOLD = 0.15;

int tauMin() { return static_cast<int>(std::floor(VoiceTracker::ANALYSIS_RATE / VoiceTracker::MAX_HZ)); }
int tauMax() { return static_cast<int>(std::ceil(VoiceTracker::ANALYSIS_RATE / VoiceTracker::MIN_HZ)); }

void setHighPass(double rate, double hz, double& b0, double& b1, double& b2, double& a1, double& a2)
{
    const double w = 2.0 * PI * hz / rate;
    const double alpha = std::sin(w) / (2.0 * 0.7071067811865476);
    const double c = std::cos(w);
    const double a0 = 1.0 + alpha;
    b0 = (1.0 + c) / 2.0 / a0;
    b1 = -(1.0 + c) / a0;
    b2 = b0;
    a1 = -2.0 * c / a0;
    a2 = (1.0 - alpha) / a0;
}

void setLowPass(double rate, double hz, double& b0, double& b1, double& b2, double& a1, double& a2)
{
    const double w = 2.0 * PI * std::min(hz, rate * 0.45) / rate;
    const double alpha = std::sin(w) / (2.0 * 0.7071067811865476);
    const double c = std::cos(w);
    const double a0 = 1.0 + alpha;
    b0 = (1.0 - c) / 2.0 / a0;
    b1 = (1.0 - c) / a0;
    b2 = b0;
    a1 = -2.0 * c / a0;
    a2 = (1.0 - alpha) / a0;
}
}

VoiceTracker::VoiceTracker(double inputRate)
    : m_inputRate(inputRate > 0.0 ? inputRate : 48000.0)
{
    m_step = m_inputRate / ANALYSIS_RATE;
    m_phase = m_step;
    setHighPass(m_inputRate, 60.0, m_highPass.b0, m_highPass.b1, m_highPass.b2, m_highPass.a1, m_highPass.a2);
    setLowPass(m_inputRate, 4000.0, m_lowPass1.b0, m_lowPass1.b1, m_lowPass1.b2, m_lowPass1.a1, m_lowPass1.a2);
    m_lowPass2 = m_lowPass1;
    m_recentLevels.fill(-120.0);
    m_tuning = tuningFor(m_settings.sensitivity);
}

void VoiceTracker::setSettings(const VoiceTrackerSettings& settings)
{
    m_pending = settings;
    m_settingsChanged = true;
}

size_t VoiceTracker::process(const float* samples, size_t frames, VoiceEvent* out, size_t maxEvents)
{
    size_t count = 0;
    for (size_t i = 0; i < frames; ++i) {
        m_inputFrame = i;
        const double y = m_lowPass2.run(m_lowPass1.run(m_highPass.run(samples[i])));
        while (m_phase <= 1.0) {
            const double s = m_prevInput + (y - m_prevInput) * m_phase;
            m_buffer[m_write % BUFFER] = static_cast<float>(s);
            ++m_write;
            if (++m_sinceHop >= HOP) {
                m_sinceHop = 0;
                analyse(out, maxEvents, count);
            }
            m_phase += m_step;
        }
        m_phase -= 1.0;
        m_prevInput = y;
    }
    return count;
}

size_t VoiceTracker::flush(VoiceEvent* out, size_t maxEvents)
{
    size_t count = 0;
    m_inputFrame = 0;
    if (m_sounding >= 0) {
        pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOff, m_sounding, 0);
    }
    m_sounding = -1;
    m_note = -1;
    m_candidate = -1;
    m_candidateFrames = 0;
    m_unvoicedFrames = 0;
    m_recentCount = 0;
    return count;
}

void VoiceTracker::pushEvent(VoiceEvent* out, size_t maxEvents, size_t& count, VoiceEvent::Type type, int pitch, int velocity,
                             double delay)
{
    if (count < maxEvents) {
        out[count++] = VoiceEvent { type, pitch, velocity, m_inputFrame, delay };
    }
}

double VoiceTracker::framesDelay(int frames)
{
    // The first of `frames` frames was decided on a window centred half a window back
    return (std::max(frames - 1, 0) * HOP + WINDOW / 2) / ANALYSIS_RATE;
}

int VoiceTracker::velocityForLevel(double db) const
{
    const double v = 40.0 + (db - m_settings.gateDb) * 2.5;
    return std::clamp(static_cast<int>(std::lround(v)), 30, 127);
}

bool VoiceTracker::detect(double& periodOut, double& aperiodicityOut)
{
    const int maxTau = tauMax();
    const int minTau = tauMin();
    const size_t needed = static_cast<size_t>(WINDOW + maxTau);
    aperiodicityOut = 1.0;
    // The newest WINDOW samples against the ones `tau` earlier. The buffer starts as silence, so
    // the first notes after opening the microphone are found as fast as later ones.
    std::array<float, BUFFER> linear;
    const size_t first = m_write + BUFFER - needed;
    for (size_t k = 0; k < needed; ++k) {
        linear[k] = m_buffer[(first + k) % BUFFER];
    }
    const float* now = linear.data() + maxTau; // the newest WINDOW samples
    m_diff[0] = 1.0;
    double running = 0.0;
    for (int tau = 1; tau <= maxTau; ++tau) {
        const float* then = now - tau;
        double d = 0.0;
        for (int j = 0; j < WINDOW; ++j) {
            const double e = static_cast<double>(now[j]) - then[j];
            d += e * e;
        }
        running += d;
        m_diff[tau] = running > 0.0 ? d * tau / running : 1.0;
    }

    int best = -1;
    for (int tau = minTau; tau <= maxTau; ++tau) {
        if (m_diff[tau] < YIN_THRESHOLD) {
            while (tau + 1 <= maxTau && m_diff[tau + 1] < m_diff[tau]) {
                ++tau;
            }
            best = tau;
            break;
        }
    }
    if (best < 0) {
        best = minTau;
        for (int tau = minTau + 1; tau <= maxTau; ++tau) {
            if (m_diff[tau] < m_diff[best]) {
                best = tau;
            }
        }
    }
    aperiodicityOut = m_diff[best];
    if (aperiodicityOut > m_tuning.maxAperiodicity || best <= minTau || best >= maxTau) {
        return false;
    }
    // Parabola through the dip and its neighbours
    const double a = m_diff[best - 1];
    const double b = m_diff[best];
    const double c = m_diff[best + 1];
    const double denom = a - 2.0 * b + c;
    double shift = denom > 1e-12 ? 0.5 * (a - c) / denom : 0.0;
    shift = std::clamp(shift, -0.5, 0.5);
    periodOut = best + shift;
    return true;
}

void VoiceTracker::analyse(VoiceEvent* out, size_t maxEvents, size_t& count)
{
    if (m_sinceStartFrames < (1 << 20)) {
        ++m_sinceStartFrames;
    }
    // Level over the newest window
    double sum = 0.0;
    const size_t available = std::min<size_t>(m_write, WINDOW);
    for (size_t k = 0; k < available; ++k) {
        const double s = m_buffer[(m_write - 1 - k) % BUFFER];
        sum += s * s;
    }
    const double db = available > 0 ? 10.0 * std::log10(sum / available + 1e-12) : -120.0;
    m_levelDb = db;
    double quietest = db;
    for (const double l : m_recentLevels) {
        quietest = std::min(quietest, l);
    }
    m_recentLevels[m_levelIndex] = db;
    m_levelIndex = (m_levelIndex + 1) % static_cast<int>(m_recentLevels.size());

    if (m_settingsChanged) {
        m_settingsChanged = false;
        const bool notesMove = m_pending.octaveShift != m_settings.octaveShift || m_pending.allowedNotes != m_settings.allowedNotes
                               || m_pending.lowNote != m_settings.lowNote || m_pending.highNote != m_settings.highNote;
        if (notesMove && m_note >= 0) {
            pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOff, m_note, 0);
            m_note = -1;
            m_sounding = -1;
        }
        m_settings = m_pending;
        m_tuning = tuningFor(m_settings.sensitivity);
    }

    double period = 0.0;
    double aperiodicity = 1.0;
    const bool voiced = db > m_settings.gateDb && detect(period, aperiodicity);
    if (!voiced) {
        m_heardPitch = 0.0;
        m_candidate = -1;
        m_candidateFrames = 0;
        m_recentCount = 0;
        if (m_note >= 0 && ++m_unvoicedFrames >= RELEASE_FRAMES) {
            pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOff, m_note, 0, framesDelay(RELEASE_FRAMES));
            m_sounding = -1;
            m_note = -1;
            m_unvoicedFrames = 0;
        }
        return;
    }
    m_unvoicedFrames = 0;

    // Median of the last three pitches: drops one-frame octave slips
    const double raw = 69.0 + 12.0 * std::log2(ANALYSIS_RATE / period / 440.0);
    m_recentPitch[m_recentCount % 3] = raw;
    ++m_recentCount;
    double sung = raw;
    if (m_recentCount >= 3) {
        std::array<double, 3> sorted = m_recentPitch;
        std::sort(sorted.begin(), sorted.end());
        sung = sorted[1];
    }
    // From here on, pitches are what would be played: after the octave shift
    const double pitch = sung + 12.0 * m_settings.octaveShift;
    m_heardPitch = pitch;
    const int target = correctedNote(pitch, m_note);
    if (target < 0) {
        return; // no note allowed at all
    }
    // Sung steadily near some semitone (also when the note it plays is another one)
    const bool steady = std::abs(pitch - std::round(pitch)) < m_tuning.startTolerance;

    // The note change limit (advanced): a new note waits until enough time has passed since the
    // last one started; the note playing holds meanwhile
    const int minStartFrames = m_settings.minNoteSeconds > 0.0
                               ? static_cast<int>(std::ceil(m_settings.minNoteSeconds * ANALYSIS_RATE / HOP)) : 0;
    const bool mayStart = m_sinceStartFrames >= minStartFrames;

    // `frames`: how many frames it took to decide (the note began that long ago). A note the limit
    // held back starts now, as it is heard (no delay), so a recording matches what played.
    const auto start = [&](int note, int frames, bool heldBack) {
        m_note = note;
        m_sounding = note;
        pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOn, note, velocityForLevel(db), heldBack ? 0.0 : framesDelay(frames));
        m_sinceStartFrames = 0;
        m_noteFrames = 0;
        m_candidate = -1;
        m_candidateFrames = 0;
    };

    if (m_note < 0) {
        if (steady) {
            if (target == m_candidate) {
                ++m_candidateFrames;
            } else {
                m_candidate = target;
                m_candidateFrames = 1;
            }
        } else {
            m_candidate = -1;
            m_candidateFrames = 0;
        }
        if (m_candidate >= 0 && m_candidateFrames >= m_tuning.startFrames && mayStart) {
            start(m_candidate, m_candidateFrames, m_candidateFrames > m_tuning.startFrames);
        }
        return;
    }

    ++m_noteFrames;
    if (m_noteFrames > RESTRIKE_MIN_FRAMES && db - quietest > RESTRIKE_RISE_DB && target == m_note && mayStart) {
        pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOff, m_note, 0, framesDelay(1));
        start(m_note, 1, false);
        m_recentLevels.fill(db);
        return;
    }

    if (target != m_note && std::abs(pitch - m_note) > m_tuning.moveDeviation) {
        if (target == m_candidate) {
            ++m_candidateFrames;
        } else {
            m_candidate = target;
            m_candidateFrames = 1;
        }
        const int needed = std::abs(target - m_note) >= 2 ? m_tuning.jumpFrames : m_tuning.moveFrames;
        if (m_candidateFrames >= needed && mayStart) {
            const bool heldBack = m_candidateFrames > needed;
            pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOff, m_note, 0, heldBack ? 0.0 : framesDelay(m_candidateFrames));
            start(m_candidate, m_candidateFrames, heldBack);
        }
    } else {
        m_candidate = -1;
        m_candidateFrames = 0;
    }
}

int VoiceTracker::correctedNote(double pitch, int prefer) const
{
    return correctNote(pitch, m_settings, prefer);
}

int au::voicemidi::correctNote(double pitch, const VoiceTrackerSettings& settings, int prefer)
{
    const int low = std::clamp(std::min(settings.lowNote, settings.highNote), 0, 127);
    const int high = std::clamp(std::max(settings.lowNote, settings.highNote), 0, 127);
    const uint16_t mask = settings.allowedNotes & 0xFFF;
    if (mask == 0) {
        return -1;
    }
    // Outside the range: move by octaves into it when the range is wide enough
    while (pitch < low - 0.5 && pitch + 12.0 <= high + 0.5) {
        pitch += 12.0;
    }
    while (pitch > high + 0.5 && pitch - 12.0 >= low - 0.5) {
        pitch -= 12.0;
    }
    const auto allowed = [&](int n) { return n >= low && n <= high && (mask >> (n % 12)) & 1; };
    int best = -1;
    double bestDistance = 1e9;
    for (int n = low; n <= high; ++n) {
        if (!allowed(n)) {
            continue;
        }
        const double d = std::abs(pitch - n);
        if (d < bestDistance - 1e-9) {
            best = n;
            bestDistance = d;
        }
    }
    // Half way between two allowed notes: keep the one playing
    if (prefer >= 0 && allowed(prefer) && std::abs(pitch - prefer) <= bestDistance + 1e-9) {
        return prefer;
    }
    return best;
}

VoiceTracker::Tuning VoiceTracker::tuningFor(double sensitivity)
{
    const double s = std::clamp(sensitivity, 0.0, 1.0);
    Tuning t;
    // At least 2 frames: a window across two notes can read as a third one for a frame
    t.startFrames = std::max(2, static_cast<int>(std::lround(5.0 - 4.0 * s)));
    t.moveFrames = std::max(2, static_cast<int>(std::lround(10.0 - 8.0 * s)));
    t.jumpFrames = std::max(2, static_cast<int>(std::lround(5.0 - 4.0 * s)));
    t.moveDeviation = 0.8 - 0.4 * s;
    t.startTolerance = 0.35 + 0.2 * s;
    t.maxAperiodicity = 0.2 + 0.2 * s;
    return t;
}

uint16_t au::voicemidi::scaleNotes(int tonic, ScaleKind scale)
{
    static const std::array<std::vector<int>, 9> steps { {
        { 0, 2, 4, 5, 7, 9, 11 },       // Major
        { 0, 2, 3, 5, 7, 8, 10 },       // Minor (natural)
        { 0, 2, 3, 5, 7, 8, 11 },       // Harmonic minor
        { 0, 2, 4, 7, 9 },              // Major pentatonic
        { 0, 3, 5, 7, 10 },             // Minor pentatonic
        { 0, 3, 5, 6, 7, 10 },          // Blues
        { 0, 2, 3, 5, 7, 9, 10 },       // Dorian
        { 0, 2, 4, 5, 7, 9, 10 },       // Mixolydian
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, // Chromatic
    } };
    const size_t index = std::min<size_t>(static_cast<size_t>(scale), steps.size() - 1);
    const int root = ((tonic % 12) + 12) % 12;
    uint16_t mask = 0;
    for (const int step : steps[index]) {
        mask |= static_cast<uint16_t>(1u << ((root + step) % 12));
    }
    return mask;
}
