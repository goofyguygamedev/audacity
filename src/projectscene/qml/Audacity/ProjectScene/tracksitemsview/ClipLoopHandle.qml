/*
 * Audacity: A Digital Audio Editor
 */
import QtQuick

// daw/main: the loop-extend handle in the top-right corner of an audio clip. Dragged right, it repeats the clip's
// audio; dragged back, it shortens it again. Reports the mouse position in `target`'s coordinates.
Item {
    id: root

    property Item target: null
    property color color: "#666666"
    readonly property alias pressed: mouseArea.pressed

    signal dragStarted(real x)
    signal dragMoved(real x)
    signal dragFinished(real x)
    signal dragCanceled

    implicitWidth: 14
    implicitHeight: 14

    Rectangle {
        anchors.fill: parent
        radius: 3
        color: mouseArea.pressed || mouseArea.containsMouse ? Qt.darker(root.color, 1.3) : root.color
        border.width: 1
        border.color: Qt.rgba(0, 0, 0, 0.35)
    }

    // A loop arrow
    Canvas {
        id: icon

        anchors.fill: parent
        anchors.margins: 3

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.strokeStyle = "white"
            ctx.lineWidth = 1.4
            const cx = width / 2
            const cy = height / 2
            const r = Math.min(width, height) / 2 - 0.5
            ctx.beginPath()
            ctx.arc(cx, cy, r, -Math.PI * 0.15, Math.PI * 1.4, false)
            ctx.stroke()
            // Arrow head at the start of the arc
            const ax = cx + r * Math.cos(-Math.PI * 0.15)
            const ay = cy + r * Math.sin(-Math.PI * 0.15)
            ctx.beginPath()
            ctx.moveTo(ax - 3, ay - 1)
            ctx.lineTo(ax, ay)
            ctx.lineTo(ax + 0.5, ay - 3)
            ctx.stroke()
        }
    }

    MouseArea {
        id: mouseArea

        anchors.fill: parent
        anchors.margins: -3
        hoverEnabled: true
        preventStealing: true
        cursorShape: Qt.SizeHorCursor

        function targetX(mouse) {
            return root.target ? mapToItem(root.target, mouse.x, mouse.y).x : mouse.x
        }

        onPressed: function (mouse) {
            root.dragStarted(targetX(mouse))
        }

        onPositionChanged: function (mouse) {
            if (pressed) {
                root.dragMoved(targetX(mouse))
            }
        }

        onReleased: function (mouse) {
            root.dragFinished(targetX(mouse))
        }

        onCanceled: root.dragCanceled()
    }
}
