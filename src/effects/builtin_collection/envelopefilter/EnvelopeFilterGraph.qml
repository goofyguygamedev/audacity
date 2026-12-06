/*
 * Audacity: A Digital Audio Editor
 */
// daw/main: frequency response of the envelope filter. The shaded band is the sweep range; the
// bright curve follows the live cutoff during playback (and sits at rest otherwise); the bar on
// the left is the envelope.
import QtQuick

import Muse.UiComponents

Item {
    id: root

    required property var model     // EnvelopeFilterViewModel

    implicitWidth: 560
    implicitHeight: 200

    readonly property real minHz: 20
    readonly property real maxHz: 20000
    readonly property real minDb: -36
    readonly property real maxDb: 18
    readonly property real meterWidth: 10
    readonly property real cutoff: model.live ? model.liveValue : model.restFreq

    function xForHz(hz, w) {
        const left = meterWidth + 8
        return left + (w - left) * Math.log(hz / minHz) / Math.log(maxHz / minHz)
    }

    function hzForX(x, w) {
        const left = meterWidth + 8
        return minHz * Math.pow(maxHz / minHz, (x - left) / (w - left))
    }

    function yForDb(db, h) {
        const clamped = Math.max(minDb, Math.min(maxDb, db))
        return (maxDb - clamped) / (maxDb - minDb) * h
    }

    // Magnitude of the 2nd-order prototype the DSP uses, in dB.
    function responseDb(hz, fc) {
        const q = model.resonance
        const w = hz / fc
        const den = Math.sqrt((1 - w * w) * (1 - w * w) + (w / q) * (w / q))
        const comp = 1 / Math.sqrt(Math.max(1, q))
        let mag
        if (model.mode === 0) {
            mag = comp / den
        } else if (model.mode === 2) {
            mag = comp * w * w / den
        } else {
            mag = (w / q) / den
        }
        return 20 * Math.log10(Math.max(mag, 1e-6))
    }

    onCutoffChanged: canvas.requestPaint()

    Connections {
        target: root.model
        function onParamsChanged() { canvas.requestPaint() }
        function onLiveChanged() { canvas.requestPaint() }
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
        anchors.margins: 8

        onPaint: {
            const ctx = getContext("2d")
            const w = width
            const h = height - 14 // room for the frequency labels
            ctx.reset()

            const accent = ui.theme.accentColor
            const text = ui.theme.fontPrimaryColor
            const grid = ui.theme.strokeColor

            // Grid: decades and 0 dB.
            ctx.lineWidth = 1
            ctx.strokeStyle = grid
            ctx.fillStyle = text
            ctx.font = "10px sans-serif"
            const marks = [[50, "50"], [100, "100"], [200, "200"], [500, "500"], [1000, "1k"],
                           [2000, "2k"], [5000, "5k"], [10000, "10k"]]
            for (let i = 0; i < marks.length; ++i) {
                const x = Math.round(root.xForHz(marks[i][0], w)) + 0.5
                ctx.globalAlpha = 0.5
                ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, h); ctx.stroke()
                ctx.globalAlpha = 0.7
                ctx.fillText(marks[i][1], x - 8, h + 12)
            }
            const zeroY = Math.round(root.yForDb(0, h)) + 0.5
            ctx.globalAlpha = 0.8
            ctx.beginPath(); ctx.moveTo(root.meterWidth + 8, zeroY); ctx.lineTo(w, zeroY); ctx.stroke()

            // Sweep range.
            const lo = Math.min(model.restFreq, model.peakFreq)
            const hi = Math.max(model.restFreq, model.peakFreq)
            ctx.globalAlpha = 0.15
            ctx.fillStyle = accent
            ctx.fillRect(root.xForHz(lo, w), 0, Math.max(2, root.xForHz(hi, w) - root.xForHz(lo, w)), h)

            function curve(fc, alpha, lineWidth) {
                ctx.globalAlpha = alpha
                ctx.strokeStyle = accent
                ctx.lineWidth = lineWidth
                ctx.beginPath()
                for (let x = root.meterWidth + 8; x <= w; x += 2) {
                    const y = root.yForDb(root.responseDb(root.hzForX(x, w), fc), h)
                    if (x === root.meterWidth + 8) {
                        ctx.moveTo(x, y)
                    } else {
                        ctx.lineTo(x, y)
                    }
                }
                ctx.stroke()
            }

            // Ghost curves at both ends of the sweep, then the current one.
            curve(model.restFreq, 0.3, 1)
            curve(model.peakFreq, 0.3, 1)
            curve(root.cutoff, 1.0, 2)

            const cx = Math.round(root.xForHz(root.cutoff, w)) + 0.5
            ctx.globalAlpha = 0.6
            ctx.lineWidth = 1
            ctx.beginPath(); ctx.moveTo(cx, 0); ctx.lineTo(cx, h); ctx.stroke()

            // Envelope meter.
            ctx.globalAlpha = 0.25
            ctx.fillStyle = text
            ctx.fillRect(0, 0, root.meterWidth, h)
            const level = model.live ? Math.max(0, Math.min(1, model.liveLevel)) : 0
            ctx.globalAlpha = 1.0
            ctx.fillStyle = accent
            ctx.fillRect(0, h * (1 - level), root.meterWidth, h * level)
        }
    }

    StyledTextLabel {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 12
        text: Math.round(root.cutoff) + " Hz"
        opacity: root.model.live ? 1.0 : 0.6
    }
}
