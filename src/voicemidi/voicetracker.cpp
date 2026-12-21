/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030)
*/
#include "voicetracker.h"

#include <algorithm>
#include <cmath>

using namespace au::voicemidi;

namespace {
constexpr double PI = 3.14159265358979323846;

// Frames of 4 ms
constexpr int START_FRAMES = 3;        // 12 ms near one semitone starts a note
constexpr int MOVE_FRAMES = 6;         // 24 ms away from the note moves it
constexpr int JUMP_FRAMES = 3;         // ... 12 ms for a jump of 2 semitones or more
constexpr int RELEASE_FRAMES = 10;     // 40 ms without a clear pitch stops it
constexpr int RESTRIKE_MIN_FRAMES = 20; // a note must have sounded 80 ms before it is struck again
constexpr double RESTRIKE_RISE_DB = 12.0;
constexpr double START_TOLERANCE = 0.45; // semitones from the nearest note to start it
constexpr double MOVE_DEVIATION = 0.6;   // semitones from the note before it may move
constexpr double YIN_THRESHOLD = 0.15;
constexpr double MAX_APERIODICITY = 0.3;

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

double au::voicemidi::gateForSensitivity(double sensitivity)
{
    return -25.0 - 40.0 * std::clamp(sensitivity, 0.0, 1.0);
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

void VoiceTracker::pushEvent(VoiceEvent* out, size_t maxEvents, size_t& count, VoiceEvent::Type type, int pitch, int velocity)
{
    if (count < maxEvents) {
        out[count++] = VoiceEvent { type, pitch, velocity };
    }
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
    if (aperiodicityOut > MAX_APERIODICITY || best <= minTau || best >= maxTau) {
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
        if (m_pending.octaveShift != m_settings.octaveShift && m_sounding >= 0) {
            pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOff, m_sounding, 0);
            m_sounding = -1;
            m_note = -1;
        }
        m_settings = m_pending;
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
            pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOff, m_sounding, 0);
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
    double pitch = raw;
    if (m_recentCount >= 3) {
        std::array<double, 3> sorted = m_recentPitch;
        std::sort(sorted.begin(), sorted.end());
        pitch = sorted[1];
    }
    m_heardPitch = pitch;
    const int nearest = static_cast<int>(std::lround(pitch));

    const auto start = [&](int note) {
        m_note = note;
        m_sounding = std::clamp(note + 12 * m_settings.octaveShift, 0, 127);
        pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOn, m_sounding, velocityForLevel(db));
        m_noteFrames = 0;
        m_candidate = -1;
        m_candidateFrames = 0;
    };

    if (m_note < 0) {
        if (std::abs(pitch - nearest) < START_TOLERANCE) {
            if (nearest == m_candidate) {
                ++m_candidateFrames;
            } else {
                m_candidate = nearest;
                m_candidateFrames = 1;
            }
        } else {
            m_candidate = -1;
            m_candidateFrames = 0;
        }
        if (m_candidate >= 0 && m_candidateFrames >= START_FRAMES) {
            start(m_candidate);
        }
        return;
    }

    ++m_noteFrames;
    if (m_noteFrames > RESTRIKE_MIN_FRAMES && db - quietest > RESTRIKE_RISE_DB && std::abs(pitch - m_note) < MOVE_DEVIATION) {
        pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOff, m_sounding, 0);
        start(m_note);
        m_recentLevels.fill(db);
        return;
    }

    if (std::abs(pitch - m_note) > MOVE_DEVIATION) {
        if (nearest == m_candidate) {
            ++m_candidateFrames;
        } else {
            m_candidate = nearest;
            m_candidateFrames = 1;
        }
        const int needed = std::abs(nearest - m_note) >= 2 ? JUMP_FRAMES : MOVE_FRAMES;
        if (m_candidateFrames >= needed) {
            pushEvent(out, maxEvents, count, VoiceEvent::Type::NoteOff, m_sounding, 0);
            start(m_candidate);
        }
    } else {
        m_candidate = -1;
        m_candidateFrames = 0;
    }
}
