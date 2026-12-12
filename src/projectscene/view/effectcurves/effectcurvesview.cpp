/*
* Audacity: A Digital Audio Editor
*
* daw/main: effect curves on clips and MIDI boxes (ADR-0015)
*/
#include "effectcurvesview.h"

#include <algorithm>
#include <cmath>

#include <QCursor>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include "framework/global/translation.h"

#include "au3-clip-processing/EffectCurveSpline.h"

using namespace au::projectscene;
using namespace au::effectcurves;

namespace {
constexpr qreal TOLERANCE = 10.0;   // px from the line that still grabs it
constexpr qreal POINT_RADIUS = 4.0;
constexpr qreal MARGIN = 4.0;

const QColor PALETTE[] = {
    QColor(0xFF, 0xB5, 0x47), QColor(0x4F, 0xC3, 0xF7), QColor(0xF0, 0x62, 0x92), QColor(0xAE, 0xD5, 0x81),
    QColor(0xBA, 0x68, 0xC8), QColor(0xFF, 0x8A, 0x65), QColor(0x4D, 0xB6, 0xAC), QColor(0xFF, 0xF1, 0x76),
};
}

EffectCurvesView::EffectCurvesView(QQuickItem* parent)
    : QQuickPaintedItem(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    setAntialiasing(true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
}

void EffectCurvesView::componentComplete()
{
    QQuickPaintedItem::componentComplete();
    subscribe();
    reload();
}

void EffectCurvesView::subscribe()
{
    if (m_subscribed || !effectCurves()) {
        return;
    }
    m_subscribed = true;
    effectCurves()->curvesChanged().onNotify(this, [this]() { reload(); });
}

void EffectCurvesView::setTrackId(const QVariant& id)
{
    const auto value = static_cast<trackedit::TrackId>(id.toLongLong());
    if (value == m_trackId) {
        return;
    }
    m_trackId = value;
    emit trackIdChanged();
    reload();
}

void EffectCurvesView::setClipId(qint64 id)
{
    if (id == m_clipId) {
        return;
    }
    m_clipId = id;
    emit clipIdChanged();
    reload();
}

void EffectCurvesView::setOriginTime(double t)
{
    if (t == m_originTime) {
        return;
    }
    m_originTime = t;
    emit originTimeChanged();
    update();
}

void EffectCurvesView::setZoom(double z)
{
    if (z == m_zoom) {
        return;
    }
    m_zoom = z;
    emit zoomChanged();
    update();
}

void EffectCurvesView::setDrawingTop(qreal top)
{
    if (top == m_drawingTop) {
        return;
    }
    m_drawingTop = top;
    emit drawingTopChanged();
    update();
}

void EffectCurvesView::reload()
{
    if (!isComponentComplete()) {
        return;
    }
    subscribe();
    const bool hadCurves = !m_curves.empty();
    m_curves.clear();
    if (effectCurves() && m_trackId != trackedit::INVALID_TRACK) {
        m_curves = effectCurves()->curves(m_trackId, m_clipId);
    }
    if (hadCurves || !m_curves.empty()) {
        emit curvesChanged();
    }
    if (m_hoverCurve >= static_cast<int>(m_curves.size())) {
        m_hoverCurve = -1;
    }
    update();
}

double EffectCurvesView::xOf(double t) const
{
    return (t - m_originTime) * m_zoom;
}

double EffectCurvesView::tOf(double x) const
{
    return m_zoom > 0 ? m_originTime + x / m_zoom : m_originTime;
}

qreal EffectCurvesView::curveTop() const
{
    return m_drawingTop + MARGIN;
}

qreal EffectCurvesView::curveBottom() const
{
    return std::max(curveTop() + 1.0, height() - MARGIN);
}

double EffectCurvesView::yOfAmount(double v) const
{
    return curveBottom() - v * (curveBottom() - curveTop());
}

double EffectCurvesView::amountOfY(double y) const
{
    const double h = curveBottom() - curveTop();
    return h > 0 ? std::clamp((curveBottom() - y) / h, 0.0, 1.0) : 0.0;
}

double EffectCurvesView::uOf(const EffectCurveInfo& c, double t) const
{
    return c.end > c.start ? (t - c.start) / (c.end - c.start) : 0.0;
}

QColor EffectCurvesView::colorOf(const EffectCurveInfo& c) const
{
    if (!c.hasEffect) {
        return QColor(0x9E, 0x9E, 0x9E);
    }
    return PALETTE[c.curveId % (sizeof(PALETTE) / sizeof(PALETTE[0]))];
}

std::optional<EffectCurvesView::Hit> EffectCurvesView::hitAt(const QPointF& pos) const
{
    if (pos.y() < m_drawingTop) {
        return std::nullopt;
    }
    std::optional<Hit> best;
    double bestDistance = TOLERANCE;
    // The last curve is drawn on top: look at it first
    for (int i = static_cast<int>(m_curves.size()) - 1; i >= 0; --i) {
        const auto& c = m_curves[static_cast<size_t>(i)];
        const double x0 = xOf(c.visibleStart);
        const double x1 = xOf(c.visibleEnd);
        if (pos.x() < x0 - POINT_RADIUS || pos.x() > x1 + POINT_RADIUS) {
            continue;
        }
        const double u = uOf(c, tOf(std::clamp(pos.x(), x0, x1)));
        const double lineDistance = std::abs(yOfAmount(effectcurve::evaluate(c.points, u)) - pos.y());
        if (lineDistance < bestDistance) {
            bestDistance = lineDistance;
            best = Hit { i, effectcurve::nearestPoint(c.points, u) };
        }
        // Dots grab a little wider than the line
        const int n = static_cast<int>(c.points.size());
        for (int p = 0; p < n; ++p) {
            const double t = c.start + effectcurve::pointX(p, n) * (c.end - c.start);
            if (t < c.visibleStart - 1e-9 || t > c.visibleEnd + 1e-9) {
                continue;
            }
            const double d = std::hypot(xOf(t) - pos.x(), yOfAmount(c.points[static_cast<size_t>(p)]) - pos.y());
            if (d < bestDistance) {
                bestDistance = d;
                best = Hit { i, p };
            }
        }
    }
    return best;
}

void EffectCurvesView::paint(QPainter* painter)
{
    if (m_curves.empty() || m_zoom <= 0) {
        return;
    }
    painter->setRenderHint(QPainter::Antialiasing, true);
    QFont font = painter->font();
    font.setPixelSize(10);
    painter->setFont(font);
    const QFontMetricsF metrics(font);

    for (size_t i = 0; i < m_curves.size(); ++i) {
        const auto& c = m_curves[i];
        const double x0 = std::max(0.0, xOf(c.visibleStart));
        const double x1 = std::min(width(), xOf(c.visibleEnd));
        if (x1 <= x0) {
            continue;
        }
        QColor color = colorOf(c);
        const bool dim = !c.hasEffect || !c.effectActive;
        const bool highlighted = static_cast<int>(i) == m_hoverCurve || (m_dragging && c.curveId == m_dragCurveId);
        if (dim) {
            color.setAlphaF(0.55);
        }

        // The area under the curve, faintly, so it reads as "how much"
        QPainterPath line;
        const double step = 2.0;
        for (double x = x0;; x += step) {
            const double xx = std::min(x, x1);
            const double y = yOfAmount(effectcurve::evaluate(c.points, uOf(c, tOf(xx))));
            if (xx == x0) {
                line.moveTo(xx, y);
            } else {
                line.lineTo(xx, y);
            }
            if (xx >= x1) {
                break;
            }
        }
        QPainterPath area = line;
        area.lineTo(x1, curveBottom());
        area.lineTo(x0, curveBottom());
        area.closeSubpath();
        QColor fill = color;
        fill.setAlphaF(highlighted ? 0.18 : 0.10);
        painter->fillPath(area, fill);

        QPen pen(color, highlighted ? 2.5 : 1.75);
        if (!c.hasEffect) {
            pen.setStyle(Qt::DashLine);
        }
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(line);

        // The dots
        const int n = static_cast<int>(c.points.size());
        painter->setPen(QPen(QColor(0, 0, 0, 160), 1.0));
        painter->setBrush(color);
        for (int p = 0; p < n; ++p) {
            const double t = c.start + effectcurve::pointX(p, n) * (c.end - c.start);
            if (t < c.visibleStart - 1e-9 || t > c.visibleEnd + 1e-9) {
                continue;
            }
            const double x = xOf(t);
            if (x < -POINT_RADIUS || x > width() + POINT_RADIUS) {
                continue;
            }
            const bool active = m_dragging && c.curveId == m_dragCurveId && p == m_dragPoint;
            const qreal r = active ? POINT_RADIUS + 1.5 : POINT_RADIUS;
            painter->drawEllipse(QPointF(x, yOfAmount(c.points[static_cast<size_t>(p)])), r, r);
        }

        // The effect's name, stacked when there are several curves
        QString label = c.hasEffect ? QString::fromStdString(c.effectName)
                        //: Label of an effect curve whose effect was removed from the track's effect stack
                        : muse::qtrc("projectscene", "Effect removed");
        if (c.hasEffect && !c.effectActive) {
            //: Label of an effect curve whose effect is switched off; %1 is the effect's name
            label = muse::qtrc("projectscene", "%1 (off)").arg(label);
        }
        const QRectF textRect(x0 + 4, curveTop() + i * (metrics.height() + 3), metrics.horizontalAdvance(label) + 8, metrics.height() + 2);
        if (textRect.bottom() < height() && textRect.left() < x1) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0, 0, 0, 120));
            painter->drawRoundedRect(textRect, 3, 3);
            painter->setPen(color.lighter(130));
            painter->drawText(textRect, Qt::AlignCenter, label);
        }
    }
}

void EffectCurvesView::mousePressEvent(QMouseEvent* event)
{
    const auto hit = hitAt(event->position());
    if (!hit) {
        event->ignore();
        return;
    }
    const auto& c = m_curves[static_cast<size_t>(hit->curve)];
    if (event->button() == Qt::RightButton) {
        emit curveContextMenuRequested(hit->curve, event->position().x(), event->position().y());
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton || hit->point < 0) {
        event->ignore();
        return;
    }
    m_dragging = true;
    m_dragMoved = false;
    m_dragOwner = c.owner;
    m_dragCurveId = c.curveId;
    m_dragPoint = hit->point;
    m_dragPoints = c.points;
    setKeepMouseGrab(true);
    setCursor(Qt::SizeVerCursor);
    event->accept();
    update();
}

void EffectCurvesView::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_dragging || m_dragPoint < 0 || m_dragPoint >= static_cast<int>(m_dragPoints.size())) {
        event->ignore();
        return;
    }
    const double amount = amountOfY(event->position().y());
    if (m_dragPoints[static_cast<size_t>(m_dragPoint)] != amount) {
        m_dragPoints[static_cast<size_t>(m_dragPoint)] = amount;
        m_dragMoved = true;
        if (effectCurves()) {
            effectCurves()->setCurvePoints(m_dragOwner, m_dragCurveId, m_dragPoints, false);
        }
    }
    event->accept();
}

void EffectCurvesView::mouseReleaseEvent(QMouseEvent* event)
{
    if (!m_dragging) {
        event->ignore();
        return;
    }
    m_dragging = false;
    setKeepMouseGrab(false);
    unsetCursor();
    if (m_dragMoved && effectCurves()) {
        effectCurves()->setCurvePoints(m_dragOwner, m_dragCurveId, m_dragPoints, true);
    }
    event->accept();
    update();
}

void EffectCurvesView::mouseDoubleClickEvent(QMouseEvent* event)
{
    const auto hit = hitAt(event->position());
    if (!hit || event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    showSettings(hit->curve);
    event->accept();
}

void EffectCurvesView::wheelEvent(QWheelEvent* event)
{
    // Ctrl and Shift zoom and scroll the timeline
    if (event->angleDelta().y() == 0 || (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
        event->ignore();
        return;
    }
    const auto hit = hitAt(event->position());
    if (!hit) {
        event->ignore();
        return;
    }
    const auto& c = m_curves[static_cast<size_t>(hit->curve)];
    const int count = static_cast<int>(c.points.size()) + (event->angleDelta().y() > 0 ? 1 : -1);
    if (count < effectcurve::minPoints || count > effectcurve::maxPoints) {
        event->accept();
        return;
    }
    const auto owner = c.owner;
    const auto id = c.curveId;
    const auto points = effectcurve::resampled(c.points, count);
    if (effectCurves()) {
        effectCurves()->setCurvePoints(owner, id, points, true);
    }
    event->accept();
}

void EffectCurvesView::hoverMoveEvent(QHoverEvent* event)
{
    std::optional<Hit> hit;
    if (!m_dragging) {
        hit = hitAt(event->position());
    }
    const int hover = hit ? hit->curve : -1;
    if (hover != m_hoverCurve) {
        m_hoverCurve = hover;
        update();
    }
    if (hit) {
        setCursor(Qt::SizeVerCursor);
    } else if (!m_dragging) {
        unsetCursor();
    }
    // Let the clip or lane below see the mouse too
    event->ignore();
}

void EffectCurvesView::hoverLeaveEvent(QHoverEvent* event)
{
    if (m_hoverCurve != -1) {
        m_hoverCurve = -1;
        update();
    }
    if (!m_dragging) {
        unsetCursor();
    }
    event->ignore();
}

QVariantMap EffectCurvesView::curveInfo(int index) const
{
    QVariantMap info;
    if (index < 0 || index >= static_cast<int>(m_curves.size())) {
        return info;
    }
    const auto& c = m_curves[static_cast<size_t>(index)];
    info["name"] = QString::fromStdString(c.effectName);
    info["hasEffect"] = c.hasEffect;
    info["active"] = c.effectActive;
    return info;
}

void EffectCurvesView::showSettings(int index)
{
    if (index < 0 || index >= static_cast<int>(m_curves.size()) || !effectCurves()) {
        return;
    }
    effectCurves()->showCurveEffect(m_trackId, m_curves[static_cast<size_t>(index)].curveId);
}

void EffectCurvesView::resetCurve(int index)
{
    if (index < 0 || index >= static_cast<int>(m_curves.size()) || !effectCurves()) {
        return;
    }
    const auto c = m_curves[static_cast<size_t>(index)];
    effectCurves()->setCurvePoints(c.owner, c.curveId, effectcurve::defaultPoints(), true);
}

void EffectCurvesView::removeCurve(int index)
{
    if (index < 0 || index >= static_cast<int>(m_curves.size()) || !effectCurves()) {
        return;
    }
    const auto c = m_curves[static_cast<size_t>(index)];
    effectCurves()->removeCurve(c.owner, c.curveId);
}

void EffectCurvesView::addCurve(int regionIndex, const QString& effectId)
{
    if (!effectCurves() || effectId.isEmpty()) {
        return;
    }
    EffectCurveOwner owner;
    owner.trackId = m_trackId;
    if (m_clipId >= 0) {
        owner.clipId = m_clipId;
    } else {
        owner.regionIndex = regionIndex;
    }
    effectCurves()->addCurve(owner, effectId.toStdString());
}
