/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: the track's waveform in "Make MIDI instrument from audio", with the range to sample
 * (drag its edges, or drag elsewhere to draw a new range), the slice starts and the loop start.
 * Wheel zooms around the mouse, Shift+wheel (or a sideways wheel) and the scrollbar scroll, and
 * dragging an edge past the side of the view scrolls it along.
 */
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

Item {
    id: root

    //! (min, max) pairs over the whole view
    property var peaks: []
    //! function(start, end, buckets) returning (min, max) pairs; used when zoomed in
    property var peakProvider: null
    property real viewStart: 0
    property real viewEnd: 1
    property real rangeStart: 0
    property real rangeEnd: 1
    property var sliceTimes: []
    //! 0..1 of the range; negative = not shown
    property real loopStart: -1

    signal rangeStartMoved(real time)
    signal rangeEndMoved(real time)
    signal rangeDrawn(real start, real end)

    //! The part of the view that is shown
    property real visStart: viewStart
    property real visEnd: viewEnd
    readonly property real minSpan: 0.01
    readonly property bool zoomed: visStart > viewStart + 1e-9 || visEnd < viewEnd - 1e-9

    implicitHeight: wave.height + 6 + controls.implicitHeight

    QtObject {
        id: prv

        // Peaks drawn for the shown part: the pairs and the time span they cover
        property var shownPeaks: []
        property real shownStart: 0
        property real shownEnd: 1
    }

    function timeToX(t) {
        const span = Math.max(1e-9, root.visEnd - root.visStart)
        return (t - root.visStart) / span * wave.width
    }

    function xToTime(x) {
        const span = Math.max(1e-9, root.visEnd - root.visStart)
        return root.visStart + Math.max(0, Math.min(wave.width, x)) / wave.width * span
    }

    function setVisible(start, end) {
        const full = root.viewEnd - root.viewStart
        let span = Math.max(Math.min(root.minSpan, full), Math.min(full, end - start))
        start = Math.max(root.viewStart, Math.min(root.viewEnd - span, start))
        root.visStart = start
        root.visEnd = start + span
        refreshPeaks()
    }

    function zoomAround(time, factor) {
        const span = (root.visEnd - root.visStart) * factor
        const ratio = (time - root.visStart) / Math.max(1e-9, root.visEnd - root.visStart)
        setVisible(time - ratio * span, time - ratio * span + span)
    }

    function scrollBy(seconds) {
        setVisible(root.visStart + seconds, root.visEnd + seconds)
    }

    function showRange() {
        const len = Math.max(root.minSpan, root.rangeEnd - root.rangeStart)
        setVisible(root.rangeStart - len * 0.15, root.rangeEnd + len * 0.15)
    }

    function showAll() {
        setVisible(root.viewStart, root.viewEnd)
    }

    function refreshPeaks() {
        if (!root.zoomed || !root.peakProvider) {
            prv.shownPeaks = root.peaks
            prv.shownStart = root.viewStart
            prv.shownEnd = root.viewEnd
            canvas.requestPaint()
            return
        }
        peakTimer.restart()
        canvas.requestPaint()
    }

    onPeaksChanged: refreshPeaks()
    onViewStartChanged: showAll()
    onViewEndChanged: showAll()
    onRangeStartChanged: canvas.requestPaint()
    onRangeEndChanged: canvas.requestPaint()
    onSliceTimesChanged: canvas.requestPaint()
    onLoopStartChanged: canvas.requestPaint()
    onWidthChanged: refreshPeaks()

    Timer {
        id: peakTimer

        interval: 40
        onTriggered: {
            const start = root.visStart
            const end = root.visEnd
            prv.shownPeaks = root.peakProvider(start, end, Math.max(16, Math.round(wave.width)))
            prv.shownStart = start
            prv.shownEnd = end
            canvas.requestPaint()
        }
    }

    Item {
        id: wave

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 110

        Rectangle {
            anchors.fill: parent
            color: ui.theme.textFieldColor
            border.color: ui.theme.strokeColor
            border.width: 1
            radius: 3
        }

        Canvas {
            id: canvas

            anchors.fill: parent
            anchors.margins: 1

            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                const w = width
                const h = height
                const mid = h / 2
                const x0 = root.timeToX(root.rangeStart)
                const x1 = root.timeToX(root.rangeEnd)

                // The sampled range
                ctx.fillStyle = Qt.rgba(ui.theme.accentColor.r, ui.theme.accentColor.g, ui.theme.accentColor.b, 0.18)
                ctx.fillRect(x0, 0, Math.max(1, x1 - x0), h)

                // Waveform: brighter inside the range. Each pair covers its own slice of time, so
                // stale pairs (while new ones load after a zoom) still land in the right place.
                const peaks = prv.shownPeaks
                const n = peaks.length / 2
                const step = (prv.shownEnd - prv.shownStart) / Math.max(1, n)
                for (let i = 0; i < n; ++i) {
                    const xa = root.timeToX(prv.shownStart + i * step)
                    const xb = root.timeToX(prv.shownStart + (i + 1) * step)
                    if (xb < 0 || xa > w) {
                        continue
                    }
                    const lo = peaks[i * 2]
                    const hi = peaks[i * 2 + 1]
                    const inside = xa >= x0 && xa <= x1
                    ctx.fillStyle = inside ? ui.theme.accentColor : ui.theme.fontPrimaryColor
                    ctx.globalAlpha = inside ? 0.95 : 0.35
                    ctx.fillRect(xa, mid - hi * mid * 0.95, Math.max(1, xb - xa), Math.max(1, (hi - lo) * mid * 0.95))
                }
                ctx.globalAlpha = 1

                // Slice starts
                ctx.strokeStyle = ui.theme.fontPrimaryColor
                ctx.lineWidth = 1
                for (let s = 0; s < root.sliceTimes.length; ++s) {
                    const x = Math.round(root.timeToX(root.sliceTimes[s])) + 0.5
                    if (x < -1 || x > w + 1) {
                        continue
                    }
                    ctx.globalAlpha = 0.8
                    ctx.beginPath()
                    ctx.moveTo(x, 0)
                    ctx.lineTo(x, h)
                    ctx.stroke()
                    ctx.fillStyle = ui.theme.fontPrimaryColor
                    ctx.font = "9px sans-serif"
                    if (root.sliceTimes.length <= 48 || root.zoomed) {
                        ctx.fillText(String(s + 1), x + 2, 10)
                    }
                }
                ctx.globalAlpha = 1

                // Loop start
                if (root.loopStart >= 0) {
                    const lx = Math.round(x0 + (x1 - x0) * root.loopStart) + 0.5
                    ctx.strokeStyle = "#f5a623"
                    ctx.setLineDash([4, 3])
                    ctx.beginPath()
                    ctx.moveTo(lx, 0)
                    ctx.lineTo(lx, h)
                    ctx.stroke()
                    ctx.setLineDash([])
                    ctx.fillStyle = "#f5a623"
                    ctx.font = "9px sans-serif"
                    ctx.fillText(qsTrc("projectscene", "loop"), lx + 3, h - 4)
                }

                // Range edges, with an arrow at the side when an edge is out of view
                ctx.fillStyle = ui.theme.accentColor
                ctx.fillRect(x0 - 1, 0, 3, h)
                ctx.fillRect(x1 - 2, 0, 3, h)
                const arrow = function (x, dir) {
                    ctx.beginPath()
                    ctx.moveTo(x, mid - 6)
                    ctx.lineTo(x + dir * 7, mid)
                    ctx.lineTo(x, mid + 6)
                    ctx.closePath()
                    ctx.fill()
                }
                if (x0 < 0) {
                    arrow(9, -1)
                }
                if (x1 > w) {
                    arrow(w - 9, 1)
                }
            }
        }

        MouseArea {
            id: mouse

            property int dragging: 0 // 1 = start edge, 2 = end edge, 3 = drawing a new range
            property real anchorTime: 0

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: {
                const near = Math.min(Math.abs(mouseX - root.timeToX(root.rangeStart)), Math.abs(mouseX - root.timeToX(root.rangeEnd)))
                return dragging === 1 || dragging === 2 || near < 6 ? Qt.SizeHorCursor : Qt.IBeamCursor
            }

            function dragTo(x) {
                const t = root.xToTime(x)
                if (dragging === 1) {
                    root.rangeStartMoved(t)
                } else if (dragging === 2) {
                    root.rangeEndMoved(t)
                } else if (dragging === 3 && Math.abs(root.timeToX(t) - root.timeToX(anchorTime)) > 3) {
                    root.rangeDrawn(Math.min(t, anchorTime), Math.max(t, anchorTime))
                }
            }

            onPressed: function (e) {
                const ds = Math.abs(e.x - root.timeToX(root.rangeStart))
                const de = Math.abs(e.x - root.timeToX(root.rangeEnd))
                if (Math.min(ds, de) < 6) {
                    dragging = ds <= de ? 1 : 2
                } else {
                    dragging = 3
                    anchorTime = root.xToTime(e.x)
                }
            }
            onPositionChanged: function (e) {
                if (dragging !== 0) {
                    dragTo(e.x)
                }
            }
            onReleased: dragging = 0
            onCanceled: dragging = 0

            onWheel: function (e) {
                const dx = e.angleDelta.x
                const dy = e.angleDelta.y
                const span = root.visEnd - root.visStart
                if (dx !== 0 || (e.modifiers & Qt.ShiftModifier)) {
                    const notches = (dx !== 0 ? -dx : -dy) / 120
                    root.scrollBy(notches * span * 0.15)
                } else if (dy !== 0) {
                    root.zoomAround(root.xToTime(e.x), Math.pow(0.8, dy / 120))
                }
                e.accepted = true
            }

            // Dragging past a side scrolls the view along
            Timer {
                interval: 30
                repeat: true
                running: mouse.dragging !== 0 && root.zoomed && (mouse.mouseX < 12 || mouse.mouseX > wave.width - 12)
                onTriggered: {
                    const span = root.visEnd - root.visStart
                    const speed = mouse.mouseX < 12 ? -Math.min(1, (12 - mouse.mouseX) / 40) : Math.min(1, (mouse.mouseX - wave.width + 12) / 40)
                    root.scrollBy(span * 0.04 * Math.max(0.25, Math.abs(speed)) * Math.sign(speed))
                    mouse.dragTo(mouse.mouseX)
                }
            }
        }
    }

    RowLayout {
        id: controls

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: wave.bottom
        anchors.topMargin: 6
        spacing: 8

        // Scrollbar over the whole view
        Item {
            id: scrollTrack

            Layout.fillWidth: true
            implicitHeight: 12

            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: ui.theme.buttonColor
                opacity: root.zoomed ? 0.6 : 0.25
            }

            Rectangle {
                id: thumb

                readonly property real full: Math.max(1e-9, root.viewEnd - root.viewStart)

                x: (root.visStart - root.viewStart) / full * scrollTrack.width
                width: Math.max(16, (root.visEnd - root.visStart) / full * scrollTrack.width)
                height: parent.height
                radius: height / 2
                color: ui.theme.accentColor
                opacity: root.zoomed ? (thumbMouse.pressed || thumbMouse.containsMouse ? 1 : 0.75) : 0.3
            }

            MouseArea {
                id: thumbMouse

                property real grabOffset: 0

                anchors.fill: parent
                hoverEnabled: true
                enabled: root.zoomed

                function moveTo(x) {
                    const full = root.viewEnd - root.viewStart
                    const span = root.visEnd - root.visStart
                    root.setVisible(root.viewStart + (x - grabOffset) / scrollTrack.width * full,
                                    root.viewStart + (x - grabOffset) / scrollTrack.width * full + span)
                }

                onPressed: function (e) {
                    // Grab the thumb where it was clicked; a click beside it centres it there
                    grabOffset = (e.x >= thumb.x && e.x <= thumb.x + thumb.width) ? e.x - thumb.x : thumb.width / 2
                    moveTo(e.x)
                }
                onPositionChanged: function (e) {
                    if (pressed) {
                        moveTo(e.x)
                    }
                }
            }
        }

        FlatButton {
            icon: IconCode.ZOOM_OUT
            enabled: root.zoomed
            toolTipTitle: qsTrc("projectscene", "Zoom out")
            onClicked: root.zoomAround((root.visStart + root.visEnd) / 2, 2)
        }

        FlatButton {
            icon: IconCode.ZOOM_IN
            toolTipTitle: qsTrc("projectscene", "Zoom in")
            onClicked: root.zoomAround((root.visStart + root.visEnd) / 2, 0.5)
        }

        FlatButton {
            //: Sampler waveform: zoom so the chosen range fills the view
            text: qsTrc("projectscene", "Zoom to range")
            isNarrow: true
            onClicked: root.showRange()
        }

        FlatButton {
            //: Sampler waveform: show the whole track
            text: qsTrc("projectscene", "Show all")
            isNarrow: true
            enabled: root.zoomed
            onClicked: root.showAll()
        }
    }
}
