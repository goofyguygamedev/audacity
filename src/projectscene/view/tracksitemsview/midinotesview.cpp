/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "midinotesview.h"

#include <algorithm>
#include <cmath>

#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyleHints>

#include "framework/global/translation.h"

using namespace au::projectscene;
using namespace au::miditrack;

namespace {
constexpr qreal MIN_NOTE_WIDTH = 3.0;
constexpr qreal RESIZE_ZONE = 6.0;
constexpr qreal HANDLE_SIZE = 14.0;
constexpr qreal TOP_BAR = 7.0;          // the thick top edge of a loop box, dragged to move it
constexpr qreal FADE_HANDLE_RADIUS = 4.5;
constexpr qreal CURVE_POINT_RADIUS = 3.5;
constexpr qreal BAND_THRESHOLD = 4.0;
constexpr int DEFAULT_VELOCITY = 100;
constexpr int HINT_DELAY_MS = 1000;
constexpr int FLASH_MS = 500;           // colour -> white -> colour every second
constexpr double SAME_EPS = 1e-6;

bool sameNote(const au::miditrack::MidiNote& a, const au::miditrack::MidiNote& b)
{
    return a.pitch == b.pitch && std::abs(a.startTime - b.startTime) < SAME_EPS && std::abs(a.duration - b.duration) < SAME_EPS;
}

bool isBlackKey(int pitch)
{
    switch (pitch % 12) {
    case 1: case 3: case 6: case 8: case 10: return true;
    default: return false;
    }
}
}

MidiNotesView::MidiNotesView(QQuickItem* parent)
    : QQuickPaintedItem(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    setAntialiasing(true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(false);

    m_hintTimer.setSingleShot(true);
    m_hintTimer.setInterval(HINT_DELAY_MS);
    connect(&m_hintTimer, &QTimer::timeout, this, [this]() {
        if (!noteAt(m_hoverPos) && !handleAt(m_hoverPos) && !regionTopBarAt(m_hoverPos) && m_drag == DragKind::None) {
            m_showHint = true;
            update();
        }
    });

    m_flashTimer.setInterval(FLASH_MS);
    connect(&m_flashTimer, &QTimer::timeout, this, [this]() {
        m_flashOn = !m_flashOn;
        update();
    });
}

QVariant MidiNotesView::trackId() const
{
    return QVariant::fromValue(m_trackId);
}

void MidiNotesView::setTrackId(const QVariant& id)
{
    const auto newId = id.value<trackedit::TrackId>();
    if (newId == m_trackId) {
        return;
    }
    m_trackId = newId;
    emit trackIdChanged();
    reload();
}

TimelineContext* MidiNotesView::timelineContext() const
{
    return m_context;
}

void MidiNotesView::setTimelineContext(TimelineContext* context)
{
    if (m_context == context) {
        return;
    }
    if (m_context) {
        disconnect(m_context, nullptr, this, nullptr);
    }
    m_context = context;
    if (m_context) {
        connect(m_context, &TimelineContext::frameStartTimeChanged, this, [this]() { update(); });
        connect(m_context, &TimelineContext::zoomChanged, this, [this]() { update(); });
    }
    emit timelineContextChanged();
    update();
}

QColor MidiNotesView::noteColor() const
{
    return m_noteColor;
}

void MidiNotesView::setNoteColor(const QColor& color)
{
    if (m_noteColor == color) {
        return;
    }
    m_noteColor = color;
    emit noteColorChanged();
    update();
}

int MidiNotesView::noteCount() const
{
    return static_cast<int>(m_notes.size());
}

void MidiNotesView::init()
{
    if (midiTrackNotes()) {
        midiTrackNotes()->notesChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == m_trackId || id == trackedit::INVALID_TRACK) {
                reload();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
        midiTrackNotes()->pitchViewChanged().onReceive(this, [this](trackedit::TrackId id) {
            if (id == m_trackId) {
                reload();
            }
        }, muse::async::Asyncable::Mode::SetReplace);
    }
    reload();
}

void MidiNotesView::reload()
{
    const bool ok = midiTrackNotes() && m_trackId != trackedit::INVALID_TRACK;
    m_notes = ok ? midiTrackNotes()->notes(m_trackId) : MidiNotes {};
    m_regions = ok ? midiTrackNotes()->regions(m_trackId) : MidiRegions {};
    m_view = ok ? midiTrackNotes()->pitchView(m_trackId) : PitchView {};
    m_grid = ok ? midiTrackNotes()->beatGrid() : BeatGrid {};
    m_selection.erase(std::remove_if(m_selection.begin(), m_selection.end(), [this](const MidiNote& sel) {
        return std::none_of(m_notes.begin(), m_notes.end(), [&](const MidiNote& n) { return sameNote(n, sel); });
    }), m_selection.end());
    if (m_selectedRegion >= static_cast<int>(m_regions.size())) {
        selectRegion(-1);
    }
    emit notesChanged();
    update();
}

// ---- geometry

double MidiNotesView::timeToX(double t) const
{
    return m_context ? (t - m_context->frameStartTime()) * m_context->zoom() : 0.0;
}

double MidiNotesView::xToTime(double x) const
{
    return m_context && m_context->zoom() > 0 ? m_context->frameStartTime() + x / m_context->zoom() : 0.0;
}

double MidiNotesView::rowHeight() const
{
    return height() / std::max(1, m_view.rows());
}

double MidiNotesView::pitchToY(int pitch) const
{
    return (m_view.high - pitch) * rowHeight();
}

int MidiNotesView::yToPitch(double y) const
{
    return std::clamp(m_view.high - static_cast<int>(std::floor(y / rowHeight())), 0, 127);
}

double MidiNotesView::noteStep() const
{
    return m_grid.beatSeconds() / 4.0;
}

double MidiNotesView::snapRegionTime(double t) const
{
    if (m_context && m_context->isSnapEnabled()) {
        return m_context->applySnapToTime(t);
    }
    return snapToGrid(t, m_grid.barSeconds());
}

QRectF MidiNotesView::noteRect(const MidiNote& n) const
{
    const qreal x = timeToX(n.startTime);
    const qreal w = std::max<qreal>(MIN_NOTE_WIDTH, n.duration * (m_context ? m_context->zoom() : 0.0));
    return QRectF(x, pitchToY(n.pitch), w, std::max<qreal>(1.0, rowHeight() - 1.0));
}

QRectF MidiNotesView::handleRect(const MidiRegion& r) const
{
    const qreal right = timeToX(r.end);
    return QRectF(right - HANDLE_SIZE - 2, TOP_BAR + 2, HANDLE_SIZE, HANDLE_SIZE);
}

QPointF MidiNotesView::fadeHandlePos(const MidiRegion& r, bool fadeIn) const
{
    const qreal y = height() - FADE_HANDLE_RADIUS - 3;
    if (fadeIn) {
        return QPointF(std::max(timeToX(r.start + r.fadeIn), timeToX(r.start) + FADE_HANDLE_RADIUS + 2), y);
    }
    return QPointF(std::min(timeToX(r.end - r.fadeOut), timeToX(r.end) - FADE_HANDLE_RADIUS - 2), y);
}

QPointF MidiNotesView::curvePointPos(const MidiRegion& r, bool fadeIn, int index) const
{
    const std::vector<double> points = fadeCurvePoints(fadeIn ? r.fadeInCurve : r.fadeOutCurve);
    const int count = static_cast<int>(points.size());
    const double u = FadeSpline::pointX(index, count); // 0 silent end .. 1 unfaded end
    const double length = fadeIn ? r.fadeIn : r.fadeOut;
    const double t = fadeIn ? r.start + u * length : r.end - u * length;
    return QPointF(timeToX(t), height() * (1.0 - points[static_cast<size_t>(index)]));
}

MidiRegion MidiNotesView::shownRegion(size_t index) const
{
    MidiRegion r = m_regions[index];
    if (index != m_dragIndex) {
        return r;
    }
    switch (m_drag) {
    case DragKind::ExtendLoop:
        r.end = m_dragLoopEnd;
        break;
    case DragKind::MoveRegion: {
        const double delta = m_dragRegionStart - r.start;
        r.start += delta;
        r.end += delta;
        break;
    }
    case DragKind::FadeIn:
    case DragKind::FadeOut:
    case DragKind::FadeCurve:
        r.fadeIn = m_dragFades.fadeIn;
        r.fadeOut = m_dragFades.fadeOut;
        r.fadeInCurve = m_dragFades.fadeInCurve;
        r.fadeOutCurve = m_dragFades.fadeOutCurve;
        break;
    default:
        break;
    }
    return r;
}

std::optional<size_t> MidiNotesView::noteAt(const QPointF& p) const
{
    for (size_t i = m_notes.size(); i-- > 0;) {
        if (m_notes[i].pitch >= m_view.low && m_notes[i].pitch <= m_view.high && noteRect(m_notes[i]).adjusted(0, 0, 1, 1).contains(p)) {
            return i;
        }
    }
    return std::nullopt;
}

bool MidiNotesView::nearNoteEnd(size_t index, const QPointF& p) const
{
    const QRectF r = noteRect(m_notes[index]);
    return r.width() > 2 * RESIZE_ZONE && p.x() >= r.right() - RESIZE_ZONE;
}

std::optional<size_t> MidiNotesView::handleAt(const QPointF& p) const
{
    for (size_t i = 0; i < m_regions.size(); ++i) {
        if (handleRect(m_regions[i]).adjusted(-3, -3, 3, 3).contains(p)) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<size_t> MidiNotesView::regionTopBarAt(const QPointF& p) const
{
    if (p.y() < 0 || p.y() > TOP_BAR + 2) {
        return std::nullopt;
    }
    return regionAt(p.x());
}

std::optional<size_t> MidiNotesView::regionAt(double x) const
{
    for (size_t i = m_regions.size(); i-- > 0;) {
        if (x >= timeToX(m_regions[i].start) && x <= timeToX(m_regions[i].end)) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<std::pair<size_t, bool> > MidiNotesView::fadeHandleAt(const QPointF& p) const
{
    for (size_t i = 0; i < m_regions.size(); ++i) {
        for (const bool fadeIn : { true, false }) {
            const QPointF c = fadeHandlePos(m_regions[i], fadeIn);
            if (QLineF(c, p).length() <= FADE_HANDLE_RADIUS + 3) {
                return std::make_pair(i, fadeIn);
            }
        }
    }
    return std::nullopt;
}

std::optional<MidiNotesView::CurvePointHit> MidiNotesView::curvePointAt(const QPointF& p) const
{
    for (size_t i = 0; i < m_regions.size(); ++i) {
        const MidiRegion& r = m_regions[i];
        for (const bool fadeIn : { true, false }) {
            if ((fadeIn ? r.fadeIn : r.fadeOut) <= 0.0) {
                continue;
            }
            const int count = static_cast<int>(fadeCurvePoints(fadeIn ? r.fadeInCurve : r.fadeOutCurve).size());
            for (int k = 0; k < count; ++k) {
                if (QLineF(curvePointPos(r, fadeIn, k), p).length() <= CURVE_POINT_RADIUS + 4) {
                    return CurvePointHit { i, fadeIn, k };
                }
            }
        }
    }
    return std::nullopt;
}

// ---- painting

void MidiNotesView::drawFades(QPainter& painter, const MidiRegion& r, bool showPoints) const
{
    const qreal h = height();
    for (const bool fadeIn : { true, false }) {
        const double length = fadeIn ? r.fadeIn : r.fadeOut;
        if (length > 0.0) {
            const FadeSpline spline = toFadeSpline(fadeIn ? r.fadeInCurve : r.fadeOutCurve);
            const double t0 = fadeIn ? r.start : r.end - length;
            QPainterPath curve;
            QPainterPath shade;
            constexpr int STEPS = 48;
            for (int k = 0; k <= STEPS; ++k) {
                const double u = static_cast<double>(k) / STEPS;
                const double t = t0 + u * length;
                const double g = spline.evaluate(fadeIn ? u : 1.0 - u);
                const QPointF pt(timeToX(t), h * (1.0 - g));
                if (k == 0) {
                    curve.moveTo(pt);
                    shade.moveTo(pt.x(), 0);
                }
                curve.lineTo(pt);
                shade.lineTo(pt);
            }
            shade.lineTo(timeToX(t0 + length), 0);
            shade.closeSubpath();
            painter.fillPath(shade, QColor(0, 0, 0, 45)); // the faded-away part
            painter.setPen(QPen(QColor(255, 255, 255, 200), 1.4));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(curve);

            if (showPoints) {
                const int count = static_cast<int>(fadeCurvePoints(fadeIn ? r.fadeInCurve : r.fadeOutCurve).size());
                painter.setPen(QPen(QColor(0, 0, 0, 140), 1));
                painter.setBrush(Qt::white);
                for (int k = 0; k < count; ++k) {
                    painter.drawEllipse(curvePointPos(r, fadeIn, k), CURVE_POINT_RADIUS, CURVE_POINT_RADIUS);
                }
            }
        }
        // The fade handle
        const QPointF c = fadeHandlePos(r, fadeIn);
        painter.setPen(QPen(QColor(0, 0, 0, 150), 1));
        painter.setBrush(m_noteColor.lighter(150));
        painter.drawEllipse(c, FADE_HANDLE_RADIUS, FADE_HANDLE_RADIUS);
    }
}

void MidiNotesView::paint(QPainter* painter)
{
    if (!m_context) {
        return;
    }
    const qreal w = width();
    const qreal h = height();
    const qreal rowH = rowHeight();

    // Piano-roll rows: black keys slightly darker, a line above every C
    if (rowH >= 4.0) {
        for (int pitch = m_view.low; pitch <= m_view.high; ++pitch) {
            const qreal y = pitchToY(pitch);
            if (isBlackKey(pitch)) {
                painter->fillRect(QRectF(0, y, w, rowH), QColor(0, 0, 0, 28));
            }
            if (pitch % 12 == 0) {
                painter->setPen(QPen(QColor(255, 255, 255, 30), 1));
                painter->drawLine(QPointF(0, y + rowH), QPointF(w, y + rowH));
            }
        }
    }

    // Loop boxes
    for (size_t i = 0; i < m_regions.size(); ++i) {
        const MidiRegion r = shownRegion(i);
        const qreal x0 = timeToX(r.start);
        const qreal x1 = timeToX(r.end);
        if (x1 < 0 || x0 > w) {
            continue;
        }
        const bool selected = static_cast<int>(i) == m_selectedRegion;
        const QColor accent = (selected && m_flashOn) ? QColor(Qt::white) : m_noteColor;

        QColor fill = m_noteColor;
        fill.setAlphaF(selected ? 0.2 : 0.12);
        painter->fillRect(QRectF(x0, 0, x1 - x0, h), fill);

        // Where each repetition starts
        QColor divider = m_noteColor;
        divider.setAlphaF(0.45);
        painter->setPen(QPen(divider, 1, Qt::DashLine));
        for (int k = 1; r.loopLength > 0 && r.start + k * r.loopLength < r.end - 1e-6; ++k) {
            const qreal x = timeToX(r.start + k * r.loopLength);
            painter->drawLine(QPointF(x, TOP_BAR), QPointF(x, h));
        }

        QColor border = accent;
        border.setAlphaF(0.9);
        painter->setPen(QPen(border, selected ? 2.0 : 1.5));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(QRectF(x0 + 0.75, 0.75, x1 - x0 - 1.5, h - 1.5), 3, 3);
        // The thick top bar: dragged to move the box, clicked to select it
        painter->fillRect(QRectF(x0 + 1, 0, x1 - x0 - 2, TOP_BAR), border);

        // The repeat handle: a small box with a loop arrow
        const QRectF hr = handleRect(r);
        painter->setPen(Qt::NoPen);
        painter->setBrush(border);
        painter->drawRoundedRect(hr, 3, 3);
        painter->setPen(QPen(Qt::white, 1.4));
        painter->setBrush(Qt::NoBrush);
        const QRectF arc = hr.adjusted(3.5, 3.5, -3.5, -3.5);
        painter->drawArc(arc, 30 * 16, 280 * 16);
        QPainterPath arrow;
        const QPointF tip(arc.right(), arc.center().y() - arc.height() * 0.15);
        arrow.moveTo(tip + QPointF(-3, -2.5));
        arrow.lineTo(tip);
        arrow.lineTo(tip + QPointF(1.5, -3.5));
        painter->drawPath(arrow);
    }

    // Notes; the selection is outlined and, while dragged, shown where it would go
    const QColor noteBorder = m_noteColor.darker(170);
    const QColor selectedBorder(255, 255, 255);
    const bool dragging = m_drag == DragKind::MoveNotes || m_drag == DragKind::ResizeNotes;
    const bool movingRegion = m_drag == DragKind::MoveRegion;
    for (size_t i = 0; i < m_notes.size(); ++i) {
        const bool selected = isSelected(i);
        MidiNote n = (selected && dragging) ? moved(m_notes[i]) : m_notes[i];
        if (movingRegion && inRegion(m_notes[i], m_regions[m_dragIndex])) {
            n.startTime += m_dragRegionStart - m_regions[m_dragIndex].start;
        }
        if (n.pitch < m_view.low || n.pitch > m_view.high) {
            continue;
        }
        const QRectF r = noteRect(n);
        if (r.left() > w || r.right() < 0) {
            continue;
        }
        QColor fillColor = selected ? m_noteColor.lighter(135) : m_noteColor;
        fillColor.setAlphaF(0.5 + 0.5 * std::clamp(n.velocity, 1, 127) / 127.0);
        painter->setPen(QPen(selected ? selectedBorder : noteBorder, selected ? 1.6 : 1.0));
        painter->setBrush(fillColor);
        painter->drawRoundedRect(r, std::min<qreal>(2.0, r.height() / 3), std::min<qreal>(2.0, r.height() / 3));
    }

    // Fades on top of the notes
    for (size_t i = 0; i < m_regions.size(); ++i) {
        const MidiRegion r = shownRegion(i);
        if (timeToX(r.end) < 0 || timeToX(r.start) > w) {
            continue;
        }
        const bool showPoints = static_cast<int>(i) == m_hoverRegion || static_cast<int>(i) == m_selectedRegion
                                || ((m_drag == DragKind::FadeCurve || m_drag == DragKind::FadeIn || m_drag == DragKind::FadeOut) && m_dragIndex == i);
        drawFades(*painter, r, showPoints);
    }

    // Rubber band
    if (m_drag == DragKind::Band) {
        painter->setPen(QPen(QColor(255, 255, 255, 200), 1, Qt::DashLine));
        painter->setBrush(QColor(255, 255, 255, 30));
        painter->drawRect(m_band);
    }

    // Hint after the mouse rests on empty space
    if (m_showHint) {
        //: Hint shown in a MIDI track lane after the mouse rests on empty space
        const QString text = muse::qtrc("projectscene", "Double-click to add a note / Alt+click");
        QFont font = painter->font();
        font.setPixelSize(11);
        painter->setFont(font);
        const QFontMetricsF fm(font);
        QRectF box(m_hoverPos + QPointF(12, 14), QSizeF(fm.horizontalAdvance(text) + 14, fm.height() + 8));
        if (box.right() > w) {
            box.moveRight(m_hoverPos.x() - 6);
        }
        if (box.bottom() > h) {
            box.moveBottom(m_hoverPos.y() - 6);
        }
        painter->setPen(QPen(QColor(0, 0, 0, 120), 1));
        painter->setBrush(QColor(40, 40, 44, 235));
        painter->drawRoundedRect(box, 4, 4);
        painter->setPen(Qt::white);
        painter->drawText(box, Qt::AlignCenter, text);
    }
}

// ---- selection

bool MidiNotesView::isSelected(size_t index) const
{
    return std::any_of(m_selection.begin(), m_selection.end(), [&](const MidiNote& sel) { return sameNote(sel, m_notes[index]); });
}

std::vector<size_t> MidiNotesView::selectedIndices() const
{
    std::vector<size_t> result;
    for (size_t i = 0; i < m_notes.size(); ++i) {
        if (isSelected(i)) {
            result.push_back(i);
        }
    }
    return result;
}

void MidiNotesView::setSelection(const std::vector<size_t>& indices)
{
    m_selection.clear();
    for (const size_t i : indices) {
        if (i < m_notes.size()) {
            m_selection.push_back(m_notes[i]);
        }
    }
    update();
}

void MidiNotesView::selectRegion(int index)
{
    m_selectedRegion = index;
    m_flashOn = false;
    if (index >= 0) {
        m_flashTimer.start();
    } else {
        m_flashTimer.stop();
    }
    update();
}

void MidiNotesView::deleteRegion(int index)
{
    if (index < 0 || index >= static_cast<int>(m_regions.size()) || !midiTrackNotes()) {
        return;
    }
    selectRegion(-1);
    m_selection.clear();
    midiTrackNotes()->deleteRegion(m_trackId, static_cast<size_t>(index));
}

MidiNote MidiNotesView::moved(const MidiNote& n) const
{
    MidiNote r = n;
    r.startTime = std::max(0.0, n.startTime + m_dragTimeDelta);
    r.pitch = std::clamp(n.pitch + m_dragPitchDelta, 0, 127);
    r.duration = std::max(noteStep(), n.duration + m_dragDurationDelta);
    return r;
}

void MidiNotesView::commitMove(double timeDelta, int pitchDelta, double durationDelta)
{
    const std::vector<size_t> indices = selectedIndices();
    if (indices.empty() || (timeDelta == 0.0 && pitchDelta == 0 && durationDelta == 0.0)) {
        return;
    }
    m_dragTimeDelta = timeDelta;
    m_dragPitchDelta = pitchDelta;
    m_dragDurationDelta = durationDelta;
    MidiNotes updated;
    for (const size_t i : indices) {
        updated.push_back(moved(m_notes[i]));
    }
    m_dragTimeDelta = 0.0;
    m_dragPitchDelta = 0;
    m_dragDurationDelta = 0.0;
    m_selection = updated; // the moved notes stay selected
    midiTrackNotes()->updateNotes(m_trackId, indices, updated);
}

double MidiNotesView::loopEndForDrag(const MidiRegion& r, double x) const
{
    const double t = xToTime(x);
    if (m_context && m_context->isSnapEnabled()) {
        // Snap on: any point on the snap grid, so a loop can end part-way through
        const double snapped = m_context->applySnapToTime(t);
        return std::max(snapped, r.start + noteStep());
    }
    // Snap off: whole loops
    return r.start + repeatsForDrag(r, t) * r.loopLength;
}

void MidiNotesView::highlightTrackAndSeek(double time)
{
    if (selectionController()) {
        const auto selected = selectionController()->selectedTracks();
        if (selected.size() != 1 || selected.front() != m_trackId) {
            selectionController()->setSelectedTracks({ m_trackId });
        }
    }
    if (trackNavigationController() && trackNavigationController()->focusedTrack() != m_trackId) {
        trackNavigationController()->setFocus(trackedit::TrackFocus::track(m_trackId));
    }
    if (playback() && playback()->player()) {
        const double t = std::max(0.0, (m_context && m_context->isSnapEnabled()) ? m_context->applySnapToTime(time) : time);
        playback()->player()->seek(muse::secs_t(t));
    }
}

// ---- editing

bool MidiNotesView::event(QEvent* event)
{
    // Keep Delete and the arrow keys for the selected notes / loop box instead of the app's shortcuts
    if (event->type() == QEvent::ShortcutOverride && (!m_selection.empty() || m_selectedRegion >= 0)) {
        auto* key = static_cast<QKeyEvent*>(event);
        switch (key->key()) {
        case Qt::Key_Delete: case Qt::Key_Backspace: case Qt::Key_Escape:
            event->accept();
            return true;
        case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_Left: case Qt::Key_Right:
            if (!m_selection.empty()) {
                event->accept();
                return true;
            }
            break;
        default:
            break;
        }
    }
    return QQuickPaintedItem::event(event);
}

void MidiNotesView::keyPressEvent(QKeyEvent* event)
{
    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
    if (m_selection.empty()) {
        if (m_selectedRegion >= 0 && (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)) {
            deleteRegion(m_selectedRegion);
            event->accept();
            return;
        }
        if (m_selectedRegion >= 0 && event->key() == Qt::Key_Escape) {
            selectRegion(-1);
            event->accept();
            return;
        }
        event->ignore();
        return;
    }
    switch (event->key()) {
    case Qt::Key_Delete:
    case Qt::Key_Backspace: {
        const auto indices = selectedIndices();
        m_selection.clear();
        midiTrackNotes()->deleteNotes(m_trackId, indices);
        break;
    }
    case Qt::Key_Up: commitMove(0.0, shift ? 12 : 1, 0.0);
        break;
    case Qt::Key_Down: commitMove(0.0, shift ? -12 : -1, 0.0);
        break;
    case Qt::Key_Left: commitMove(-noteStep(), 0, 0.0);
        break;
    case Qt::Key_Right: commitMove(noteStep(), 0, 0.0);
        break;
    case Qt::Key_Escape:
        m_selection.clear();
        selectRegion(-1);
        break;
    default:
        event->ignore();
        return;
    }
    event->accept();
}

void MidiNotesView::mousePressEvent(QMouseEvent* event)
{
    const QPointF p = event->position();
    m_pressPos = p;
    m_dragMoved = false;
    m_showHint = false;
    m_hintTimer.stop();
    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);

    if (event->button() == Qt::RightButton) {
        if (const auto r = regionTopBarAt(p)) {
            selectRegion(static_cast<int>(*r));
            emit regionContextMenuRequested(static_cast<int>(*r), p.x(), p.y());
            event->accept();
            return;
        }
        if (const auto i = noteAt(p)) {
            // Delete the selection if the note is part of it, else just this note
            const std::vector<size_t> indices = isSelected(*i) ? selectedIndices() : std::vector<size_t> { *i };
            m_selection.clear();
            midiTrackNotes()->deleteNotes(m_trackId, indices);
            event->accept();
            return;
        }
        event->ignore();
        return;
    }

    if (event->modifiers().testFlag(Qt::ControlModifier) && !noteAt(p)) {
        event->ignore(); // Ctrl+drag selects time
        return;
    }

    if (const auto r = handleAt(p)) {
        m_drag = DragKind::ExtendLoop;
        m_dragIndex = *r;
        m_dragLoopEnd = m_regions[*r].end;
        event->accept();
        return;
    }

    if (const auto f = fadeHandleAt(p)) {
        m_dragIndex = f->first;
        m_drag = f->second ? DragKind::FadeIn : DragKind::FadeOut;
        m_dragFades = m_regions[f->first];
        event->accept();
        return;
    }

    if (const auto c = curvePointAt(p)) {
        m_dragIndex = c->region;
        m_drag = DragKind::FadeCurve;
        m_dragFades = m_regions[c->region];
        m_dragCurveFadeIn = c->fadeIn;
        m_dragCurvePoint = c->point;
        // An empty (linear) curve becomes the single point it shows
        auto& curve = c->fadeIn ? m_dragFades.fadeInCurve : m_dragFades.fadeOutCurve;
        curve = fadeCurvePoints(curve);
        event->accept();
        return;
    }

    if (const auto r = regionTopBarAt(p)) {
        forceActiveFocus(); // for Delete
        m_drag = DragKind::MoveRegion;
        m_dragIndex = *r;
        m_dragRegionStart = m_regions[*r].start;
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }

    if (const auto i = noteAt(p)) {
        forceActiveFocus(); // for Delete and the arrow keys
        selectRegion(-1);
        m_pressAddedToSelection = false;
        if (shift) {
            if (!isSelected(*i)) {
                m_selection.push_back(m_notes[*i]);
                m_pressAddedToSelection = true;
            }
        } else if (!isSelected(*i)) {
            setSelection({ *i });
        }
        m_dragIndex = *i;
        m_drag = nearNoteEnd(*i, p) ? DragKind::ResizeNotes : DragKind::MoveNotes;
        m_dragTimeDelta = 0.0;
        m_dragPitchDelta = 0;
        m_dragDurationDelta = 0.0;
        update();
        event->accept();
        return;
    }

    // Empty space: Alt+click or a double-click adds a note; a drag selects notes in a rubber band;
    // a plain click highlights the track and moves the play cursor
    const int interval = QGuiApplication::styleHints()->mouseDoubleClickInterval();
    const bool doubleClick = m_lastEmptyPress.isValid() && m_lastEmptyPress.elapsed() < interval
                             && (p - m_lastEmptyPressPos).manhattanLength() < 6;
    if (event->modifiers().testFlag(Qt::AltModifier) || doubleClick) {
        m_lastEmptyPress.invalidate();
        addNoteAt(p);
        event->accept();
        return;
    }
    m_lastEmptyPress.start();
    m_lastEmptyPressPos = p;
    forceActiveFocus();
    m_drag = DragKind::EmptyPress;
    event->accept();
}

void MidiNotesView::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF p = event->position();
    if ((p - m_pressPos).manhattanLength() >= BAND_THRESHOLD) {
        m_dragMoved = true;
    }
    switch (m_drag) {
    case DragKind::ExtendLoop:
        m_dragLoopEnd = loopEndForDrag(m_regions[m_dragIndex], p.x());
        break;
    case DragKind::MoveRegion: {
        const MidiRegion& r = m_regions[m_dragIndex];
        m_dragRegionStart = std::max(0.0, snapRegionTime(r.start + xToTime(p.x()) - xToTime(m_pressPos.x())));
        break;
    }
    case DragKind::FadeIn: {
        const MidiRegion& r = m_regions[m_dragIndex];
        m_dragFades.fadeIn = std::clamp(xToTime(p.x()) - r.start, 0.0, r.end - r.start - m_dragFades.fadeOut);
        break;
    }
    case DragKind::FadeOut: {
        const MidiRegion& r = m_regions[m_dragIndex];
        m_dragFades.fadeOut = std::clamp(r.end - xToTime(p.x()), 0.0, r.end - r.start - m_dragFades.fadeIn);
        break;
    }
    case DragKind::FadeCurve: {
        auto& curve = m_dragCurveFadeIn ? m_dragFades.fadeInCurve : m_dragFades.fadeOutCurve;
        if (m_dragCurvePoint >= 0 && m_dragCurvePoint < static_cast<int>(curve.size())) {
            curve[static_cast<size_t>(m_dragCurvePoint)] = std::clamp(1.0 - p.y() / height(), 0.0, 1.0);
        }
        break;
    }
    case DragKind::MoveNotes: {
        const MidiNote& grabbed = m_notes[m_dragIndex];
        const double rawStart = grabbed.startTime + (xToTime(p.x()) - xToTime(m_pressPos.x()));
        m_dragTimeDelta = std::max(-grabbed.startTime, snapToGrid(rawStart, noteStep()) - grabbed.startTime);
        m_dragPitchDelta = yToPitch(p.y()) - yToPitch(m_pressPos.y());
        break;
    }
    case DragKind::ResizeNotes: {
        const MidiNote& grabbed = m_notes[m_dragIndex];
        const double end = std::max(grabbed.startTime + noteStep(), snapToGrid(xToTime(p.x()), noteStep()));
        m_dragDurationDelta = end - (grabbed.startTime + grabbed.duration);
        break;
    }
    case DragKind::EmptyPress:
        if (!m_dragMoved) {
            event->accept();
            return;
        }
        m_drag = DragKind::Band;
        [[fallthrough]];
    case DragKind::Band:
        m_band = QRectF(m_pressPos, p).normalized();
        break;
    case DragKind::None:
        event->ignore();
        return;
    }
    update();
    event->accept();
}

void MidiNotesView::mouseReleaseEvent(QMouseEvent* event)
{
    const DragKind drag = m_drag;
    m_drag = DragKind::None;
    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
    switch (drag) {
    case DragKind::ExtendLoop:
        if (std::abs(m_dragLoopEnd - m_regions[m_dragIndex].end) > 1e-6) {
            midiTrackNotes()->setRegionEnd(m_trackId, m_dragIndex, m_dragLoopEnd);
        }
        break;
    case DragKind::MoveRegion:
        unsetCursor();
        if (m_dragMoved && std::abs(m_dragRegionStart - m_regions[m_dragIndex].start) > 1e-6) {
            const size_t index = m_dragIndex;
            midiTrackNotes()->moveRegion(m_trackId, index, m_dragRegionStart);
            selectRegion(static_cast<int>(index));
        } else if (!m_dragMoved) {
            // A click on the top bar selects the box (it flashes); Delete removes it
            m_selection.clear();
            selectRegion(m_selectedRegion == static_cast<int>(m_dragIndex) ? -1 : static_cast<int>(m_dragIndex));
        }
        break;
    case DragKind::FadeIn:
    case DragKind::FadeOut:
    case DragKind::FadeCurve:
        if (!(m_dragFades == m_regions[m_dragIndex])) {
            midiTrackNotes()->setRegionFades(m_trackId, m_dragIndex, m_dragFades, true);
        }
        break;
    case DragKind::MoveNotes:
    case DragKind::ResizeNotes: {
        const double timeDelta = m_dragTimeDelta;
        const int pitchDelta = m_dragPitchDelta;
        const double durationDelta = m_dragDurationDelta;
        m_dragTimeDelta = 0.0;
        m_dragPitchDelta = 0;
        m_dragDurationDelta = 0.0;
        const bool changed = timeDelta != 0.0 || pitchDelta != 0 || durationDelta != 0.0;
        if (changed) {
            commitMove(timeDelta, pitchDelta, durationDelta);
        } else if (shift && !m_pressAddedToSelection && m_dragIndex < m_notes.size()) {
            // Shift+click on a selected note (without dragging) removes it from the selection
            const MidiNote clicked = m_notes[m_dragIndex];
            m_selection.erase(std::remove_if(m_selection.begin(), m_selection.end(),
                                             [&](const MidiNote& n) { return sameNote(n, clicked); }), m_selection.end());
        }
        break;
    }
    case DragKind::Band: {
        // Select the notes the rubber band touches (Shift adds to the selection)
        if (!shift) {
            m_selection.clear();
        }
        selectRegion(-1);
        for (size_t i = 0; i < m_notes.size(); ++i) {
            if (m_notes[i].pitch >= m_view.low && m_notes[i].pitch <= m_view.high && noteRect(m_notes[i]).intersects(m_band)
                && !isSelected(i)) {
                m_selection.push_back(m_notes[i]);
            }
        }
        m_band = QRectF();
        break;
    }
    case DragKind::EmptyPress:
        if (!shift) {
            m_selection.clear();
        }
        selectRegion(-1);
        highlightTrackAndSeek(xToTime(event->position().x()));
        break;
    case DragKind::None:
        event->ignore();
        return;
    }
    update();
    event->accept();
}

void MidiNotesView::wheelEvent(QWheelEvent* event)
{
    // Over a fade: add or remove evenly spaced curve points
    const QPointF p = event->position();
    const double t = xToTime(p.x());
    if (event->angleDelta().y() != 0 && !(event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
        for (size_t i = 0; i < m_regions.size(); ++i) {
            const MidiRegion& r = m_regions[i];
            const bool inFadeIn = r.fadeIn > 0.0 && t >= r.start && t <= r.start + r.fadeIn;
            const bool inFadeOut = r.fadeOut > 0.0 && t >= r.end - r.fadeOut && t <= r.end;
            if (!inFadeIn && !inFadeOut) {
                continue;
            }
            MidiRegion fades = r;
            auto& curve = inFadeIn ? fades.fadeInCurve : fades.fadeOutCurve;
            const int count = static_cast<int>(fadeCurvePoints(curve).size());
            const int newCount = std::clamp(count + (event->angleDelta().y() > 0 ? 1 : -1), 1, FadeSpline::maxPoints);
            if (newCount != count || curve.empty()) {
                curve = resampleFadeCurve(curve, newCount);
                midiTrackNotes()->setRegionFades(m_trackId, i, fades, true);
            }
            event->accept();
            return;
        }
    }
    event->ignore(); // the timeline scrolls / zooms
}

void MidiNotesView::addNoteAt(const QPointF& p)
{
    MidiNote n;
    n.startTime = std::max(0.0, snapDown(xToTime(p.x()), noteStep()));
    n.duration = m_grid.beatSeconds();
    n.pitch = yToPitch(p.y());
    n.velocity = DEFAULT_VELOCITY;
    midiTrackNotes()->addNote(m_trackId, n);
}

void MidiNotesView::hoverMoveEvent(QHoverEvent* event)
{
    const QPointF p = event->position();
    m_hoverPos = p;
    if (m_showHint) {
        m_showHint = false;
        update();
    }
    m_hintTimer.start(); // restarts: the hint shows after the mouse rests

    const auto region = regionAt(p.x());
    const int hoverRegion = region ? static_cast<int>(*region) : -1;
    if (hoverRegion != m_hoverRegion) {
        m_hoverRegion = hoverRegion;
        update();
    }

    if (handleAt(p)) {
        setCursor(Qt::SizeHorCursor);
    } else if (fadeHandleAt(p)) {
        setCursor(Qt::SizeHorCursor);
    } else if (curvePointAt(p)) {
        setCursor(Qt::SizeVerCursor);
    } else if (regionTopBarAt(p)) {
        setCursor(Qt::OpenHandCursor);
    } else if (const auto i = noteAt(p)) {
        setCursor(nearNoteEnd(*i, p) ? Qt::SizeHorCursor : Qt::SizeAllCursor);
    } else {
        unsetCursor();
    }
    QQuickPaintedItem::hoverMoveEvent(event);
}

void MidiNotesView::hoverLeaveEvent(QHoverEvent* event)
{
    m_hintTimer.stop();
    m_hoverRegion = -1;
    if (m_showHint) {
        m_showHint = false;
    }
    update();
    QQuickPaintedItem::hoverLeaveEvent(event);
}
