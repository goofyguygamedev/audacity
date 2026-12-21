/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI, live (ADR-0030)
*/
#include "voicemidicontroller.h"

#include "voiceinput.h"

using namespace au::voicemidi;

void VoiceMidiController::init()
{
    if (liveMonitor()) {
        liveMonitor()->monitoredTrackChanged().onNotify(this, [this]() { update(); });
    }
    if (trackInputs()) {
        trackInputs()->trackInputChanged().onReceive(this, [this](trackedit::TrackId) { update(); });
        trackInputs()->devicesChanged().onNotify(this, [this]() { update(); });
    }
    update();
}

void VoiceMidiController::deinit()
{
    if (m_running && m_input) {
        m_input->stop();
    }
    m_running = false;
    m_device.clear();
}

void VoiceMidiController::update()
{
    if (!m_input || !liveMonitor() || !trackInputs()) {
        return;
    }
    const trackedit::TrackId track = liveMonitor()->monitoredTrack();
    const bool wanted = track != trackedit::INVALID_TRACK
                        && trackInputs()->trackInput(track).kind == record::TrackInputKind::Microphone;
    if (!wanted) {
        if (m_running) {
            m_input->stop();
            m_running = false;
            m_device.clear();
        }
        return;
    }
    const std::string device = trackInputs()->resolvedDevice(trackInputs()->trackInput(track));
    if (m_running && device == m_device && m_input->isListening()) {
        return;
    }
    m_running = true; // also when it failed: a device change tries again
    m_device = device;
    m_input->start(device);
}
