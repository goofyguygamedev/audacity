/*
* Audacity: A Digital Audio Editor
*
* daw/main: the lane of a MIDI track, a simple piano roll.
* - Loop boxes: drag the thick top bar to move one (snapped), click it to select it (it flashes;
*   Delete or right-click -> Delete pattern removes it), drag the top-right handle to repeat the loop.
*   Drag a box's left or right side to cut it short (or out again: the loop fills the room).
*   Ctrl+C / Ctrl+X on a selected box copies / cuts the whole pattern; Ctrl+V pastes it as a new box at
*   the mouse (snapped), or right after the copied box when the mouse is elsewhere.
*   Each box has fade-in/out handles in its bottom corners; drag on a fade curve to bend it, scroll
*   over a fade to add/remove evenly spaced curve points.
* - Notes: click selects, Shift+click adds/removes, drag on empty space selects the notes in the
*   rubber band; dragging moves (16th snap) or, at a note's right edge, resizes the selection;
*   Delete deletes; Ctrl+C / Ctrl+X / Ctrl+V copy, cut and paste notes (pasted at the mouse, 16th
*   snap, and kept inside the box they land in); arrows move (Up/Down semitone, Shift octave, Left/Right 16th); double-click or
*   Alt+click adds a note; right-click deletes.
* - A plain click on empty space highlights the track and moves the play cursor; Ctrl+drag selects time.
*/
#pragma once

#include <optional>

#include <QColor>
#include <QElapsedTimer>
#include <QQuickPaintedItem>
#include <QStringList>
#include <QTimer>

#include "framework/global/async/asyncable.h"
#include "framework/global/modularity/ioc.h"

#include "miditrack/imiditracknotes.h"
#include "playback/iplayback.h"
#include "trackedit/iselectioncontroller.h"
#include "trackedit/internal/itracknavigationcontroller.h"

#include "../timeline/timelinecontext.h"

namespace au::projectscene {
class MidiNotesView : public QQuickPaintedItem, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    Q_PROPERTY(QVariant trackId READ trackId WRITE setTrackId NOTIFY trackIdChanged FINAL)
    Q_PROPERTY(TimelineContext * context READ timelineContext WRITE setTimelineContext NOTIFY timelineContextChanged FINAL)
    Q_PROPERTY(QColor noteColor READ noteColor WRITE setNoteColor NOTIFY noteColorChanged FINAL)
    Q_PROPERTY(int noteCount READ noteCount NOTIFY notesChanged FINAL)

    muse::ContextInject<miditrack::IMidiTrackNotes> midiTrackNotes{ this };
    muse::ContextInject<playback::IPlayback> playback{ this };
    muse::ContextInject<trackedit::ISelectionController> selectionController{ this };
    muse::ContextInject<trackedit::ITrackNavigationController> trackNavigationController{ this };

public:
    explicit MidiNotesView(QQuickItem* parent = nullptr);

    QVariant trackId() const;
    void setTrackId(const QVariant& id);
    TimelineContext* timelineContext() const;
    void setTimelineContext(TimelineContext* context);
    QColor noteColor() const;
    void setNoteColor(const QColor& color);
    int noteCount() const;

    Q_INVOKABLE void init();
    Q_INVOKABLE void deleteRegion(int index);
    //! The patterns in this loop box: its own name first, then those of boxes that overlap it
    Q_INVOKABLE QStringList regionNames(int index) const;
    //! daw/main: the Quantize submenu items of a loop box's menu, and running one of them
    Q_INVOKABLE QVariantList quantizeMenuItems() const;
    Q_INVOKABLE bool quantizeRegion(int index, const QString& itemId);

    void paint(QPainter* painter) override;

signals:
    void trackIdChanged();
    void timelineContextChanged();
    void noteColorChanged();
    void notesChanged();
    //! Right-click on a loop box's top bar
    void regionContextMenuRequested(int index, qreal x, qreal y);

protected:
    bool event(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    enum class DragKind {
        None, MoveNotes, ResizeNotes, ExtendLoop, MoveRegion, TrimStart, TrimEnd, FadeIn, FadeOut, FadeCurve, Band, EmptyPress
    };

    void reload();
    void addNoteAt(const QPointF& p);
    double timeToX(double t) const;
    double xToTime(double x) const;
    double rowHeight() const;
    double pitchToY(int pitch) const;
    int yToPitch(double y) const;
    double noteStep() const; //!< 16th note, seconds
    //! The project snap when it's on, else whole bars (moving loop boxes)
    double snapRegionTime(double t) const;

    std::optional<size_t> noteAt(const QPointF& p) const;
    bool nearNoteEnd(size_t index, const QPointF& p) const;
    std::optional<size_t> handleAt(const QPointF& p) const;
    std::optional<size_t> regionTopBarAt(const QPointF& p) const;
    std::optional<size_t> regionAt(double x) const;
    //! A loop box's left (true) or right side under the mouse, dragged to trim the box
    std::optional<std::pair<size_t, bool> > regionEdgeAt(const QPointF& p) const;
    //! Where a dragged box side goes: the project snap when it's on, else 16th notes
    double snapEdgeTime(double t) const;
    //! A fade handle under the mouse: region index and fade-in (true) / fade-out
    std::optional<std::pair<size_t, bool> > fadeHandleAt(const QPointF& p) const;
    //! A fade curve point under the mouse: region, fade-in?, point index
    struct CurvePointHit {
        size_t region;
        bool fadeIn;
        int point;
    };
    std::optional<CurvePointHit> curvePointAt(const QPointF& p) const;
    QRectF noteRect(const miditrack::MidiNote& n) const;
    QRectF handleRect(const miditrack::MidiRegion& r) const;
    QPointF fadeHandlePos(const miditrack::MidiRegion& r, bool fadeIn) const;
    QPointF curvePointPos(const miditrack::MidiRegion& r, bool fadeIn, int index) const;
    //! Where a loop box's end goes when its handle is at `x`: whole loops without snap, else the snap grid
    double loopEndForDrag(const miditrack::MidiRegion& r, double x) const;
    //! The region as shown: with the drag in progress applied
    miditrack::MidiRegion shownRegion(size_t index) const;
    void drawFades(QPainter& painter, const miditrack::MidiRegion& r, bool showPoints) const;

    // Selection, kept as note values so it survives the re-sorting after an edit
    bool isSelected(size_t index) const;
    std::vector<size_t> selectedIndices() const;
    void setSelection(const std::vector<size_t>& indices);
    //! The selected notes with the current drag (or a key move) applied
    miditrack::MidiNote moved(const miditrack::MidiNote& n) const;
    void commitMove(double timeDelta, int pitchDelta, double durationDelta);
    void selectRegion(int index);
    void highlightTrackAndSeek(double time);

    // Copy and paste (a clipboard shared by all MIDI lanes)
    bool canCopy() const;
    static bool canPaste();
    void copySelection(bool cut);
    void paste();

    trackedit::TrackId m_trackId = trackedit::INVALID_TRACK;
    TimelineContext* m_context = nullptr;
    QColor m_noteColor = QColor(80, 160, 255);
    miditrack::MidiNotes m_notes;
    miditrack::MidiRegions m_regions;
    miditrack::PitchView m_view;
    miditrack::BeatGrid m_grid;
    std::vector<miditrack::MidiNote> m_selection;

    DragKind m_drag = DragKind::None;
    size_t m_dragIndex = 0;              //!< the grabbed note, or the loop box
    QPointF m_pressPos;
    bool m_dragMoved = false;
    double m_dragTimeDelta = 0.0;
    int m_dragPitchDelta = 0;
    double m_dragDurationDelta = 0.0;
    double m_dragLoopEnd = 0.0;          //!< previewed end of the loop box being extended
    double m_dragRegionStart = 0.0;      //!< previewed start of the loop box being moved
    double m_dragTrimStart = 0.0;        //!< previewed edges of the loop box being trimmed
    double m_dragTrimEnd = 0.0;
    miditrack::MidiRegion m_dragFades;   //!< previewed fades of the loop box being edited
    int m_dragCurvePoint = -1;
    bool m_dragCurveFadeIn = true;
    bool m_pressAddedToSelection = false; //!< a Shift+press added the note: don't remove it on release
    QRectF m_band;

    //! The selected loop box flashes between its colour and white
    int m_selectedRegion = -1;
    QTimer m_flashTimer;
    bool m_flashOn = false;
    int m_hoverRegion = -1;

    //! Presses on empty space are passed on, so Qt never sends this item a double-click: detect it here
    QElapsedTimer m_lastEmptyPress;
    QPointF m_lastEmptyPressPos;

    //! "Double-click to add a note" hint after the mouse rests on empty space
    QTimer m_hintTimer;
    QPointF m_hoverPos;
    bool m_hovered = false;              //!< the mouse is over the lane (paste goes there)
    bool m_showHint = false;
};
}
