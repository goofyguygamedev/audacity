/*
 * Audacity: A Digital Audio Editor
 */
// daw/main: where Orbit puts the sound, seen from above (nose = front), plus a height bar.
// Live during playback; otherwise a preview runs at the set rate.
import QtQuick

import Muse.UiComponents

Item {
    id: root

    required property var model     // OrbitViewModel

    implicitWidth: 520
    implicitHeight: 230

    property real previewPhase: 0
    property var pos: model.live ? [model.liveValue, model.liveLevel, model.liveExtra]
                                 : model.positionAt(previewPhase)
    readonly property real seconds: model.rate > 0 ? 1 / model.rate : 0

    Timer {
        interval: 33
        running: !root.model.live && root.visible
        repeat: true
        property double last: Date.now()
        onRunningChanged: last = Date.now()
        onTriggered: {
            const now = Date.now()
            root.previewPhase = (root.previewPhase + (now - last) / 1000 * root.model.rate) % 1
            last = now
        }
    }

    onPosChanged: canvas.requestPaint()

    Connections {
        target: root.model
        function onParamsChanged() { canvas.requestPaint() }
    }

    RoundedRectangle {
        anchors.fill: parent
        color: ui.theme.backgroundSecondaryColor
        border.color: ui.theme.strokeColor
        border.width: 1
        radius: 4
    }

    Canvas {
        id: canvas

        anchors.fill: parent
        anchors.margins: 10

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const accent = ui.theme.accentColor
            const text = ui.theme.fontPrimaryColor
            const grid = ui.theme.strokeColor

            const cy = height / 2
            const cx = cy + 10
            const ring = cy - 8
            const head = ring * 0.22

            // Path of the whole cycle.
            ctx.strokeStyle = accent
            ctx.globalAlpha = 0.35
            ctx.lineWidth = 2
            ctx.beginPath()
            for (let i = 0; i <= 96; ++i) {
                const p = root.model.positionAt(i / 96)
                const px = cx + p[0] * ring
                const py = cy - p[1] * ring
                if (i === 0) {
                    ctx.moveTo(px, py)
                } else {
                    ctx.lineTo(px, py)
                }
            }
            ctx.stroke()

            // Distance ring.
            ctx.globalAlpha = 0.6
            ctx.lineWidth = 1
            ctx.strokeStyle = grid
            ctx.beginPath(); ctx.arc(cx, cy, ring, 0, 2 * Math.PI); ctx.stroke()

            // Head: circle, nose (front), ears.
            ctx.globalAlpha = 0.9
            ctx.fillStyle = grid
            ctx.beginPath(); ctx.arc(cx, cy, head, 0, 2 * Math.PI); ctx.fill()
            ctx.beginPath()
            ctx.moveTo(cx - head * 0.35, cy - head * 0.9)
            ctx.lineTo(cx, cy - head * 1.45)
            ctx.lineTo(cx + head * 0.35, cy - head * 0.9)
            ctx.fill()
            ctx.fillRect(cx - head * 1.15, cy - head * 0.3, head * 0.3, head * 0.6)
            ctx.fillRect(cx + head * 0.85, cy - head * 0.3, head * 0.3, head * 0.6)

            ctx.globalAlpha = 0.7
            ctx.fillStyle = text
            ctx.font = "10px sans-serif"
            ctx.fillText(qsTrc("effects/orbit", "Front"), cx - 13, 9)
            ctx.fillText("L", cx - ring - 10, cy + 4)
            ctx.fillText("R", cx + ring + 4, cy + 4)

            // The sound: bigger when above, smaller when below.
            const p = root.pos
            const sx = cx + p[0] * ring
            const sy = cy - p[1] * ring
            const size = 7 + 4 * p[2]
            ctx.globalAlpha = 0.25
            ctx.fillStyle = accent
            ctx.beginPath(); ctx.arc(sx, sy, size * 2.2, 0, 2 * Math.PI); ctx.fill()
            ctx.globalAlpha = 1.0
            ctx.beginPath(); ctx.arc(sx, sy, size, 0, 2 * Math.PI); ctx.fill()

            // Height bar.
            const bx = cx + ring + 40
            const top = 8, bottom = height - 8
            ctx.globalAlpha = 0.6
            ctx.strokeStyle = grid
            ctx.beginPath(); ctx.moveTo(bx, top); ctx.lineTo(bx, bottom); ctx.stroke()
            ctx.beginPath(); ctx.moveTo(bx - 6, cy); ctx.lineTo(bx + 6, cy); ctx.stroke()
            ctx.globalAlpha = 0.7
            ctx.fillStyle = text
            ctx.fillText(qsTrc("effects/orbit", "Up"), bx + 10, top + 8)
            ctx.fillText(qsTrc("effects/orbit", "Ear level"), bx + 10, cy + 4)
            ctx.fillText(qsTrc("effects/orbit", "Down"), bx + 10, bottom)
            const hy = cy - p[2] * (cy - top)
            ctx.globalAlpha = 1.0
            ctx.fillStyle = accent
            ctx.beginPath(); ctx.arc(bx, hy, 6, 0, 2 * Math.PI); ctx.fill()
        }
    }

    Column {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        spacing: 4

        StyledTextLabel {
            anchors.right: parent.right
            text: root.seconds >= 1 ? qsTrc("effects/orbit", "One cycle every %1 s").arg(root.seconds.toFixed(1))
                                    : qsTrc("effects/orbit", "%1 cycles per second").arg(root.model.rate.toFixed(2))
        }

        StyledTextLabel {
            anchors.right: parent.right
            text: root.model.live ? qsTrc("effects/orbit", "Live") : qsTrc("effects/orbit", "Preview")
            opacity: 0.6
        }
    }
}
