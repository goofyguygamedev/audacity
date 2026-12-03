/*
 * Audacity: A Digital Audio Editor
 */
#include "clipfadecurveitem.h"

#include <QPainter>
#include <QPen>
#include <QPolygonF>

#include <algorithm>
#include <cmath>

#include "au3-clip-processing/ClipFades.h"

using namespace au::projectscene;

namespace {
constexpr qreal dashLength = 4;

const QColor lineColor = QColor::fromRgbF(0, 0, 0, 0.5);
const QColor shadingColor = QColor::fromRgbF(0, 0, 0, 0.2);
const QColor highlightColor = Qt::white;

::FadeType au3FadeType(FadeTypes::Type type)
{
    switch (type) {
    case FadeTypes::Type::LOGARITHMIC:
        return ::FadeType::Logarithmic;
    case FadeTypes::Type::SQUARE_ROOT:
        return ::FadeType::SquareRoot;
    case FadeTypes::Type::EQUAL_POWER:
        return ::FadeType::EqualPower;
    case FadeTypes::Type::S_CURVE:
        return ::FadeType::SCurve;
    case FadeTypes::Type::EXPONENTIAL:
        return ::FadeType::Exponential;
    case FadeTypes::Type::CUSTOM: // daw/main
        return ::FadeType::Custom;
    case FadeTypes::Type::LINEAR:
    default:
        return ::FadeType::Linear;
    }
}
}

ClipFadeCurveItem::ClipFadeCurveItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
}

template<typename T>
void ClipFadeCurveItem::set(T& member, const T& value)
{
    if (member == value) {
        return;
    }
    member = value;
    update();
}

void ClipFadeCurveItem::setIsFadeIn(bool isFadeIn) { set(m_isFadeIn, isFadeIn); }
void ClipFadeCurveItem::setFadeX(qreal x) { set(m_fadeX, x); }
void ClipFadeCurveItem::setFadeWidth(qreal width) { set(m_fadeWidth, width); }
void ClipFadeCurveItem::setFadeType(FadeTypes::Type type) { set(m_fadeType, type); }
void ClipFadeCurveItem::setLineX(qreal x) { set(m_lineX, x); }
void ClipFadeCurveItem::setDrawingTop(qreal top) { set(m_drawingTop, top); }
void ClipFadeCurveItem::setHighlighted(bool highlighted) { set(m_highlighted, highlighted); }
// daw/main
void ClipFadeCurveItem::setCurvePoints(const QVariantList& points) { set(m_curvePoints, points); }
void ClipFadeCurveItem::setShowPoints(bool show) { set(m_showPoints, show); }

// daw/main
namespace {
FadeSpline toSpline(const QVariantList& points)
{
    FadeSpline spline;
    spline.count = std::min<int>(points.size(), FadeSpline::maxPoints);
    for (int i = 0; i < spline.count; ++i) {
        spline.y[i] = static_cast<float>(std::clamp(points[i].toDouble(), 0.0, 1.0));
    }
    return spline;
}
}

// daw/main
double ClipFadeCurveItem::gainAt(double t) const
{
    return ClipFades::fadeGain(au3FadeType(m_fadeType), t, toSpline(m_curvePoints));
}

void ClipFadeCurveItem::paint(QPainter* painter)
{
    if (!painter || m_drawingTop >= height()) {
        return;
    }
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setClipRect(QRectF(0, m_drawingTop, width(), height() - m_drawingTop));

    if (m_fadeWidth >= 1) {
        drawBoundaryLine(*painter);
    }
    drawCurve(*painter);
    drawPoints(*painter); // daw/main
}

// daw/main: the control points of a custom fade, as dots on its curve
void ClipFadeCurveItem::drawPoints(QPainter& painter) const
{
    if (!m_showPoints || m_fadeWidth <= 0) {
        return;
    }
    FadeSpline spline = toSpline(m_curvePoints);
    if (m_fadeType != FadeTypes::Type::CUSTOM || !spline.isValid()) {
        // A preset fade shows the one point it becomes when dragged or scrolled over
        const ::FadeType type = au3FadeType(m_fadeType);
        spline = FadeSpline::sampled([type](double t) { return ClipFades::fadeGain(type, t, FadeSpline {}); }, 1);
    }
    // Too crowded to show
    if (m_fadeWidth / (spline.count + 1) < 6) {
        return;
    }
    constexpr qreal radius = 3.0;
    painter.setPen(QPen(lineColor, 1));
    painter.setBrush(highlightColor);
    for (int i = 0; i < spline.count; ++i) {
        const double t = FadeSpline::pointX(i, spline.count);
        const qreal position = m_isFadeIn ? t : 1 - t;
        const qreal x = m_fadeX + position * m_fadeWidth;
        if (x < -radius || x > width() + radius) {
            continue;
        }
        const qreal y = height() * (1 - spline.y[i]);
        painter.drawEllipse(QPointF(x, y), radius, radius);
    }
}

void ClipFadeCurveItem::drawBoundaryLine(QPainter& painter) const
{
    if (m_lineX < 0 || m_lineX > width()) {
        return;
    }

    const QLineF line(m_lineX, m_drawingTop, m_lineX, height());

    QPen pen(lineColor, 1, Qt::CustomDashLine, Qt::FlatCap);
    pen.setDashPattern({ dashLength, dashLength });

    // Fills the gaps between the dashes
    if (m_highlighted) {
        QPen highlightPen = pen;
        highlightPen.setColor(highlightColor);
        highlightPen.setDashOffset(dashLength);
        painter.setPen(highlightPen);
        painter.drawLine(line);
    }

    painter.setPen(pen);
    painter.drawLine(line);
}

void ClipFadeCurveItem::drawCurve(QPainter& painter) const
{
    // Only the part of the fade within this item: when zoomed in, drawing all of it would mean huge coordinates
    const qreal visibleLeft = std::max<qreal>(m_fadeX, 0);
    const qreal visibleRight = std::min<qreal>(m_fadeX + m_fadeWidth, width());
    const qreal visibleWidth = visibleRight - visibleLeft;
    if (m_fadeWidth <= 0 || visibleWidth <= 0) {
        return;
    }

    const auto au3Type = au3FadeType(m_fadeType);
    const FadeSpline spline = toSpline(m_curvePoints); // daw/main
    const int segmentCount = std::max(1, static_cast<int>(std::ceil(visibleWidth)));

    QPolygonF line;
    line.reserve(segmentCount + 1);
    for (int i = 0; i <= segmentCount; ++i) {
        const qreal x = visibleLeft + i * visibleWidth / segmentCount;
        const qreal position = (x - m_fadeX) / m_fadeWidth;
        // From the silent end of the fade
        const qreal gain = ClipFades::fadeGain(au3Type, m_isFadeIn ? position : 1 - position, spline); // daw/main: spline
        line << QPointF(x, height() * (1 - gain));
    }

    // The faded-out part, above the line: the line closed by the top of the item
    QPolygonF shading;
    shading.reserve(line.size() + 2);
    shading << QPointF(visibleLeft, 0) << line << QPointF(visibleRight, 0);

    painter.setPen(Qt::NoPen);
    painter.setBrush(shadingColor);
    painter.drawPolygon(shading);

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(lineColor, 1, Qt::SolidLine, Qt::FlatCap));
    painter.drawPolyline(line);
}
