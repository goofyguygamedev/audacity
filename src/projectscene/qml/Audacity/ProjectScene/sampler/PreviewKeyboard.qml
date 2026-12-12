/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: a small piano for previewing an instrument made from audio. Keys that make no sound
 * (above or below the slices) are dimmed. Click and slide across keys to play them.
 */
import QtQuick

import Muse.Ui
import Muse.UiComponents

Item {
    id: root

    //! The lowest key shown (a C)
    property int firstKey: 48
    property int octaves: 3
    property int lowKey: 0
    property int highKey: 127
    property var keyName: function (key) { return "" }

    signal noteOn(int key)
    signal noteOff(int key)

    implicitHeight: 64

    readonly property var whiteSteps: [0, 2, 4, 5, 7, 9, 11]
    readonly property int whiteCount: octaves * 7 + 1
    readonly property real whiteWidth: width / whiteCount

    function isPlayable(key) {
        return key >= root.lowKey && key <= root.highKey
    }

    // White keys
    Repeater {
        model: root.whiteCount

        Rectangle {
            readonly property int key: root.firstKey + Math.floor(index / 7) * 12 + root.whiteSteps[index % 7]

            x: index * root.whiteWidth
            width: root.whiteWidth - 1
            height: root.height
            radius: 2
            color: mouse.currentKey === key ? ui.theme.accentColor : (root.isPlayable(key) ? "#f4f4f4" : "#9a9a9a")
            border.color: "#505050"
            border.width: 1

            StyledTextLabel {
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 2
                anchors.horizontalCenter: parent.horizontalCenter
                visible: index % 7 === 0
                text: root.keyName(parent.key)
                color: "#303030"
                font.pixelSize: 9
            }
        }
    }

    // Black keys
    Repeater {
        model: root.octaves * 7

        Rectangle {
            readonly property int step: index % 7
            readonly property bool exists: step !== 2 && step !== 6
            readonly property int key: root.firstKey + Math.floor(index / 7) * 12 + root.whiteSteps[step] + 1

            visible: exists
            x: (index + 1) * root.whiteWidth - width / 2
            width: root.whiteWidth * 0.6
            height: root.height * 0.6
            radius: 2
            color: mouse.currentKey === key ? ui.theme.accentColor : (root.isPlayable(key) ? "#202020" : "#5a5a5a")
        }
    }

    MouseArea {
        id: mouse

        property int currentKey: -1

        anchors.fill: parent

        function keyAt(x, y) {
            const octaveWidth = root.whiteWidth * 7
            if (y < root.height * 0.6) {
                // A black key?
                const w = Math.floor(x / root.whiteWidth)
                const frac = x / root.whiteWidth - w
                const step = w % 7
                if (frac > 0.7 && step !== 2 && step !== 6 && w < root.octaves * 7) {
                    return root.firstKey + Math.floor(w / 7) * 12 + root.whiteSteps[step] + 1
                }
                if (frac < 0.3 && w > 0) {
                    const prev = (w - 1) % 7
                    if (prev !== 2 && prev !== 6) {
                        return root.firstKey + Math.floor((w - 1) / 7) * 12 + root.whiteSteps[prev] + 1
                    }
                }
            }
            const white = Math.max(0, Math.min(root.whiteCount - 1, Math.floor(x / root.whiteWidth)))
            return root.firstKey + Math.floor(white / 7) * 12 + root.whiteSteps[white % 7]
        }

        function play(key) {
            if (key === currentKey) {
                return
            }
            if (currentKey >= 0) {
                root.noteOff(currentKey)
            }
            currentKey = key
            if (key >= 0) {
                root.noteOn(key)
            }
        }

        onPressed: function (e) { play(keyAt(e.x, e.y)) }
        onPositionChanged: function (e) {
            if (pressed) {
                play(keyAt(e.x, e.y))
            }
        }
        onReleased: play(-1)
        onCanceled: play(-1)
    }
}
