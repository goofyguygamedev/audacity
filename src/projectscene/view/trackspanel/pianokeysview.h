/*
* Audacity: A Digital Audio Editor
*
* daw/main: the piano keyboard in a MIDI track's header. Its rows line up with the note rows of
* the track's lane (both read IMidiTrackNotes::pitchView). Wheel scrolls up/down the keyboard,
* Ctrl+wheel zooms the track vertically, clicking a key plays it.
*/
#pragma once

#include <QQuickPaintedItem>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "miditrack/imiditracknotes.h"
#include "trackedit/iselectioncontroller.h"
#include "trackedit/internal/itracknavigationcontroller.h"

namespace au::projectscene {
class PianoKeysView : public QQuickPaintedItem, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    Q_PROPERTY(QVariant trackId READ trackId WRITE setTrackId NOTIFY trackIdChanged FINAL)

    muse::ContextInject<miditrack::IMidiTrackNotes> midiTrackNotes{ this };
    muse::ContextInject<trackedit::ISelectionController> selectionController{ this };
    muse::ContextInject<trackedit::ITrackNavigationController> trackNavigationController{ this };

public:
    explicit PianoKeysView(QQuickItem* parent = nullptr);

    QVariant trackId() const;
    void setTrackId(const QVariant& id);

    Q_INVOKABLE void init();

    void paint(QPainter* painter) override;

signals:
    void trackIdChanged();

protected:
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void reload();
    int yToPitch(double y) const;

    trackedit::TrackId m_trackId = trackedit::INVALID_TRACK;
    miditrack::PitchView m_view;
    int m_pressedPitch = -1;
    int m_wheelRemainder = 0;
};
}
