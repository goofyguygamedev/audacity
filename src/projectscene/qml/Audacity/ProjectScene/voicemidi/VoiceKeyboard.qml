/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI (ADR-0030): a live keyboard for the Voice settings window. Notes the voice
* may play are bright, others dim, notes outside the range greyed; the note playing is filled with
* the accent colour and a line follows the pitch heard (with its cents). Clicking a key adds or
* removes its note from the picked notes.
*/
import QtQuick 2.15

import Muse.Ui 1.0

import Audacity.ProjectScene 1.0

Item {
    id: root

    required property VoiceSettingsModel settings
    property int firstNote: 24 // C1
    property int lastNote: 108 // C8

    readonly property var whiteOfPitch: [0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6]
    readonly property int whiteCount: prv.whiteIndex(lastNote) - prv.whiteIndex(firstNote) + 1
    readonly property real whiteWidth: width / whiteCount

    implicitHeight: 96

    QtObject {
        id: prv

        function isBlack(note) {
            return root.whiteOfPitch[note % 12] < 0
        }

        function whiteIndex(note) {
            // Index of the white key at or just below `note`, from note 0
            var n = isBlack(note) ? note - 1 : note
            return Math.floor(n / 12) * 7 + root.whiteOfPitch[n % 12]
        }

        // x of a key's left edge and its width
        function keyX(note) {
            var w = root.whiteWidth
            var x = (whiteIndex(note) - whiteIndex(root.firstNote)) * w
            return isBlack(note) ? x + w * 0.65 : x
        }

        function keyWidth(note) {
            return isBlack(note) ? root.whiteWidth * 0.7 : root.whiteWidth
        }

        // A continuous position for a pitch with cents: between the centres of its two notes
        function pitchX(pitch) {
            var low = Math.floor(pitch)
            var frac = pitch - low
            var a = keyX(low) + keyWidth(low) / 2
            var b = keyX(low + 1) + keyWidth(low + 1) / 2
            return a + (b - a) * frac
        }

        function noteAt(x, y) {
            // Black keys first: they lie on top
            if (y < canvas.height * 0.62) {
                for (var n = root.firstNote; n <= root.lastNote; ++n) {
                    if (isBlack(n) && x >= keyX(n) && x < keyX(n) + keyWidth(n)) {
                        return n
                    }
                }
            }
            for (var m = root.firstNote; m <= root.lastNote; ++m) {
                if (!isBlack(m) && x >= keyX(m) && x < keyX(m) + keyWidth(m)) {
                    return m
                }
            }
            return -1
        }

        property int hovered: -1
    }

    Canvas {
        id: canvas

        anchors.fill: parent

        property int allowed: root.settings.allowedNotes
        property int low: root.settings.lowNote
        property int high: root.settings.highNote
        property int playing: root.settings.playingNote
        property real heard: root.settings.heardPitch
        property int hovered: prv.hovered

        onAllowedChanged: requestPaint()
        onLowChanged: requestPaint()
        onHighChanged: requestPaint()
        onPlayingChanged: requestPaint()
        onHeardChanged: requestPaint()
        onHoveredChanged: requestPaint()
        onWidthChanged: requestPaint()

        function keyFill(note, black) {
            var inRange = note >= low && note <= high
            var on = ((allowed >> (note % 12)) & 1) === 1
            if (note === playing) {
                return ui.theme.accentColor
            }
            if (!inRange) {
                return black ? "#3a3a3a" : "#9a9a9a"
            }
            if (black) {
                return on ? "#202020" : "#5a5a5a"
            }
            return on ? "#ffffff" : "#c8c8c8"
        }

        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var h = height
            var blackH = h * 0.62
            // White keys
            for (var n = root.firstNote; n <= root.lastNote; ++n) {
                if (prv.isBlack(n)) {
                    continue
                }
                var x = prv.keyX(n)
                var w = prv.keyWidth(n)
                ctx.fillStyle = keyFill(n, false)
                ctx.fillRect(x, 0, w, h)
                ctx.strokeStyle = "#555555"
                ctx.lineWidth = 1
                ctx.strokeRect(x + 0.5, 0.5, w - 1, h - 1)
                // A dot on notes the voice may play (also readable without colour)
                if (n >= low && n <= high && ((allowed >> (n % 12)) & 1) === 1 && n !== playing) {
                    ctx.fillStyle = ui.theme.accentColor
                    ctx.beginPath()
                    ctx.arc(x + w / 2, h - 14, Math.min(3, w / 4), 0, 2 * Math.PI)
                    ctx.fill()
                }
                if (n % 12 === 0) {
                    ctx.fillStyle = "#333333"
                    ctx.font = "9px sans-serif"
                    ctx.textAlign = "center"
                    ctx.fillText("C" + (Math.floor(n / 12) - 1), x + w / 2, h - 3)
                }
            }
            // Black keys
            for (var b = root.firstNote; b <= root.lastNote; ++b) {
                if (!prv.isBlack(b)) {
                    continue
                }
                var bx = prv.keyX(b)
                var bw = prv.keyWidth(b)
                ctx.fillStyle = keyFill(b, true)
                ctx.fillRect(bx, 0, bw, blackH)
                if (b >= low && b <= high && ((allowed >> (b % 12)) & 1) === 1 && b !== playing) {
                    ctx.fillStyle = ui.theme.accentColor
                    ctx.beginPath()
                    ctx.arc(bx + bw / 2, blackH - 8, Math.min(2.5, bw / 4), 0, 2 * Math.PI)
                    ctx.fill()
                }
            }
            // Hovered key outline
            if (hovered >= 0) {
                ctx.strokeStyle = ui.theme.accentColor
                ctx.lineWidth = 2
                var hb = prv.isBlack(hovered)
                ctx.strokeRect(prv.keyX(hovered) + 1, 1, prv.keyWidth(hovered) - 2, (hb ? blackH : h) - 2)
            }
            // Range edges
            ctx.fillStyle = ui.theme.accentColor
            if (low > root.firstNote) {
                ctx.fillRect(prv.keyX(low) - 1, 0, 2, h)
            }
            if (high < root.lastNote) {
                ctx.fillRect(prv.keyX(high) + prv.keyWidth(high) - 1, 0, 2, h)
            }
            // The pitch heard
            if (heard > 0 && heard >= root.firstNote && heard <= root.lastNote) {
                var px = prv.pitchX(heard)
                ctx.strokeStyle = "#e0402e"
                ctx.lineWidth = 2
                ctx.beginPath()
                ctx.moveTo(px, 0)
                ctx.lineTo(px, h)
                ctx.stroke()
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor

        onPositionChanged: function (mouse) {
            prv.hovered = prv.noteAt(mouse.x, mouse.y)
        }
        onExited: prv.hovered = -1
        onClicked: function (mouse) {
            var note = prv.noteAt(mouse.x, mouse.y)
            if (note >= 0) {
                root.settings.togglePickedNote(note % 12)
            }
        }
    }
}
