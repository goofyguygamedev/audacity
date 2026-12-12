/*
* Audacity: A Digital Audio Editor
*
* daw/main: draws the effect curves of an audio clip, or of all the MIDI boxes of a track, and edits
* them like custom fades (ADR-0015): drag near a dot to move it up or down, the wheel on a curve adds
* or removes dots, double-click opens the effect's settings, right-click offers its menu.
* Only takes the mouse near a curve; the rest goes through to the clip or lane below.
*/
#pragma once

#include <optional>
#include <vector>

#include <QColor>
#include <QQuickPaintedItem>
#include <QVariantMap>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "effectcurves/ieffectcurves.h"

namespace au::projectscene {
class EffectCurvesView : public QQuickPaintedItem, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    Q_PROPERTY(QVariant trackId READ trackId WRITE setTrackId NOTIFY trackIdChanged FINAL)
    //! The audio clip whose curves to show; -1 for the MIDI boxes of the track
    Q_PROPERTY(qint64 clipId READ clipId WRITE setClipId NOTIFY clipIdChanged FINAL)
    //! The timeline time at x = 0, and pixels per second
    Q_PROPERTY(double originTime READ originTime WRITE setOriginTime NOTIFY originTimeChanged FINAL)
    Q_PROPERTY(double zoom READ zoom WRITE setZoom NOTIFY zoomChanged FINAL)
    //! Nothing is drawn or taken above this
    Q_PROPERTY(qreal drawingTop READ drawingTop WRITE setDrawingTop NOTIFY drawingTopChanged FINAL)
    Q_PROPERTY(int curveCount READ curveCount NOTIFY curvesChanged FINAL)

    muse::ContextInject<effectcurves::IEffectCurves> effectCurves{ this };

public:
    explicit EffectCurvesView(QQuickItem* parent = nullptr);

    void paint(QPainter* painter) override;

    QVariant trackId() const { return QVariant::fromValue(m_trackId); }
    void setTrackId(const QVariant& id);
    qint64 clipId() const { return m_clipId; }
    void setClipId(qint64 id);
    double originTime() const { return m_originTime; }
    void setOriginTime(double t);
    double zoom() const { return m_zoom; }
    void setZoom(double z);
    qreal drawingTop() const { return m_drawingTop; }
    void setDrawingTop(qreal top);
    int curveCount() const { return static_cast<int>(m_curves.size()); }

    //! { name, hasEffect, active } of curve `index`
    Q_INVOKABLE QVariantMap curveInfo(int index) const;
    Q_INVOKABLE void showSettings(int index);
    Q_INVOKABLE void resetCurve(int index);
    Q_INVOKABLE void removeCurve(int index);
    //! Adds a curve driving `effectId` to MIDI box `regionIndex` (lane views) or to the clip (clip views)
    Q_INVOKABLE void addCurve(int regionIndex, const QString& effectId);

signals:
    void trackIdChanged();
    void clipIdChanged();
    void originTimeChanged();
    void zoomChanged();
    void drawingTopChanged();
    void curvesChanged();
    //! Right-click on curve `index`, at (x, y) in this item
    void curveContextMenuRequested(int index, qreal x, qreal y);

protected:
    void componentComplete() override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;

private:
    struct Hit {
        int curve = -1;
        int point = -1;
    };

    void reload();
    void subscribe();

    double xOf(double t) const;
    double tOf(double x) const;
    qreal curveTop() const;
    qreal curveBottom() const;
    double yOfAmount(double v) const;
    double amountOfY(double y) const;
    //! Where along curve `c` (0..1) timeline time `t` is
    double uOf(const effectcurves::EffectCurveInfo& c, double t) const;
    std::optional<Hit> hitAt(const QPointF& pos) const;
    QColor colorOf(const effectcurves::EffectCurveInfo& c) const;

    trackedit::TrackId m_trackId = trackedit::INVALID_TRACK;
    qint64 m_clipId = -1;
    double m_originTime = 0.0;
    double m_zoom = 1.0;
    qreal m_drawingTop = 0.0;
    bool m_subscribed = false;

    std::vector<effectcurves::EffectCurveInfo> m_curves;
    int m_hoverCurve = -1;

    // Dragging a dot
    bool m_dragging = false;
    bool m_dragMoved = false;
    effectcurves::EffectCurveOwner m_dragOwner;
    uint64_t m_dragCurveId = 0;
    int m_dragPoint = -1;
    std::vector<double> m_dragPoints;
};
}
