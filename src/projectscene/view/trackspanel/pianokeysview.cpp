/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "pianokeysview.h"

#include <algorithm>
#include <cmath>

#include <QPainter>
#include <QWheelEvent>

#include "au3-note-track/NoteTrackSynth.h"

using namespace au::projectscene;
using namespace au::miditrack;

namespace {
constexpr int WHEEL_STEP = 120; // one notch
constexpr int SCROLL_SEMITONES_PER_NOTCH = 2;
constexpr double ZOOM_PER_NOTCH = 0.85;
constexpr int PREVIEW_VELOCITY = 100;

bool isBlackKey(int pitch)
{
    switch (pitch % 12) {
    case 1: case 3: case 6: case 8: case 10: return true;
    default: return false;
    }
}
}

PianoKeysView::PianoKeysView(QQuickItem* parent)
    : QQuickPaintedItem(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    setAntialiasing(true);
    setAcceptedMouseButtons(Qt::LeftButton);
}

QVariant PianoKeysView::trackId() const
{
    return QVariant::fromValue(m_trackId);
}

void PianoKeysView::setTrackId(const QVariant& id)
{
    const auto newId = id.value<trackedit::TrackId>();
    if (newId == m_trackId) {
        return;
    }
    m_trackId = newId;
    emit trackIdChanged();
    reload();
}

void PianoKeysView::init()
{
    if (midiTrackNotes()) {
        midiTrackNotes()->pitchViewChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == m_trackId) {
                reload();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
        // A fitted view follows the notes
        midiTrackNotes()->notesChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == m_trackId || id == trackedit::INVALID_TRACK) {
                reload();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
    }
    reload();
}

void PianoKeysView::reload()
{
    m_view = (midiTrackNotes() && m_trackId != trackedit::INVALID_TRACK) ? midiTrackNotes()->pitchView(m_trackId) : PitchView {};
    update();
}

int PianoKeysView::yToPitch(double y) const
{
    const double rowH = height() / std::max(1, m_view.rows());
    return std::clamp(m_view.high - static_cast<int>(std::floor(y / rowH)), m_view.low, m_view.high);
}

void PianoKeysView::paint(QPainter* painter)
{
    const qreal w = width();
    const qreal rowH = height() / std::max(1, m_view.rows());

    painter->fillRect(QRectF(0, 0, w, height()), QColor(250, 250, 250));
    QFont font = painter->font();
    font.setPixelSize(std::clamp(static_cast<int>(rowH) - 1, 7, 10));
    painter->setFont(font);

    for (int pitch = m_view.low; pitch <= m_view.high; ++pitch) {
        const qreal y = (m_view.high - pitch) * rowH;
        const bool pressed = pitch == m_pressedPitch;
        if (isBlackKey(pitch)) {
            painter->fillRect(QRectF(0, y, w * 0.62, rowH), pressed ? QColor(90, 150, 230) : QColor(40, 40, 44));
        } else if (pressed) {
            painter->fillRect(QRectF(0, y, w, rowH), QColor(150, 195, 250));
        }
        // Lines between white keys (B-C and E-F have no black key between them)
        const int pc = pitch % 12;
        if (pc == 0 || pc == 5) {
            painter->setPen(QPen(QColor(0, 0, 0, pc == 0 ? 110 : 50), 1));
            painter->drawLine(QPointF(0, y + rowH), QPointF(w, y + rowH));
        }
        if (pc == 0 && rowH >= 7) {
            painter->setPen(QColor(60, 60, 60));
            painter->drawText(QRectF(0, y, w - 2, rowH), Qt::AlignRight | Qt::AlignVCenter,
                              QString("C%1").arg(pitch / 12 - 1));
        }
    }
    painter->setPen(QPen(QColor(0, 0, 0, 90), 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(QRectF(0.5, 0.5, w - 1, height() - 1));
}

void PianoKeysView::wheelEvent(QWheelEvent* event)
{
    if (!midiTrackNotes() || m_trackId == trackedit::INVALID_TRACK) {
        event->ignore();
        return;
    }
    m_wheelRemainder += event->angleDelta().y();
    const int notches = m_wheelRemainder / WHEEL_STEP;
    if (notches == 0) {
        event->accept();
        return;
    }
    m_wheelRemainder -= notches * WHEEL_STEP;

    PitchView view = m_view;
    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        // Wheel up zooms in (fewer, taller rows) around the key under the mouse
        view = zoomPitchView(view, std::pow(ZOOM_PER_NOTCH, notches), yToPitch(event->position().y()));
    } else {
        view = scrollPitchView(view, notches * SCROLL_SEMITONES_PER_NOTCH);
    }
    midiTrackNotes()->setPitchView(m_trackId, view);
    event->accept();
}

void PianoKeysView::mousePressEvent(QMouseEvent* event)
{
    m_pressedPitch = yToPitch(event->position().y());
    // Highlight this track first: the live synth plays the highlighted MIDI track's sound
    if (selectionController() && trackNavigationController() && m_trackId != trackedit::INVALID_TRACK) {
        const auto selected = selectionController()->selectedTracks();
        if (selected.size() != 1 || selected.front() != m_trackId) {
            selectionController()->setSelectedTracks({ m_trackId });
        }
        if (trackNavigationController()->focusedTrack() != m_trackId) {
            trackNavigationController()->setFocus(trackedit::TrackFocus::track(m_trackId));
        }
    }
    notetracksynth::LiveSynth::Get().NoteOn(m_pressedPitch, PREVIEW_VELOCITY);
    update();
    event->accept();
}

void PianoKeysView::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_pressedPitch >= 0) {
        notetracksynth::LiveSynth::Get().NoteOff(m_pressedPitch);
    }
    m_pressedPitch = -1;
    update();
    event->accept();
}
