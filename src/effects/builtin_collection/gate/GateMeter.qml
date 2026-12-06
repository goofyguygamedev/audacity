/*
 * Audacity: A Digital Audio Editor
 */
// daw/main: input level against the gate's thresholds, plus whether the gate is open.
import QtQuick

import Muse.UiComponents

Item {
    id: root

    required property var model     // GateViewModel

    implicitWidth: 520
    implicitHeight: 64

    readonly property real minDb: -80
    readonly property real levelDb: model.live && model.liveLevel > 0 ? 20 * Math.log10(model.liveLevel) : minDb
    readonly property real gain: model.live ? model.liveValue : 0
    readonly property bool isOpen: gain > 0.5

    function frac(db) {
        return Math.max(0, Math.min(1, (db - minDb) / -minDb))
    }

    RoundedRectangle {
        anchors.fill: parent
        color: ui.theme.backgroundSecondaryColor
        border.color: ui.theme.strokeColor
        border.width: 1
        radius: 4
    }

    Rectangle {
        id: lamp

        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: track.verticalCenter
        width: 14
        height: 14
        radius: 7
        color: root.isOpen ? ui.theme.accentColor : "transparent"
        border.color: root.isOpen ? ui.theme.accentColor : ui.theme.strokeColor
        border.width: 2
        opacity: root.model.live ? 1.0 : 0.5
    }

    StyledTextLabel {
        anchors.left: lamp.right
        anchors.leftMargin: 6
        anchors.verticalCenter: lamp.verticalCenter
        width: 48
        horizontalAlignment: Text.AlignLeft
        text: !root.model.live ? qsTrc("effects/gate", "Idle")
                               : root.isOpen ? qsTrc("effects/gate", "Open") : qsTrc("effects/gate", "Closed")
    }

    Item {
        id: track

        anchors.left: lamp.right
        anchors.leftMargin: 64
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.top: parent.top
        anchors.topMargin: 14
        height: 16

        Rectangle {
            anchors.fill: parent
            radius: 2
            color: ui.theme.strokeColor
            opacity: 0.4
        }

        // Input level.
        Rectangle {
            width: parent.width * root.frac(root.levelDb)
            height: parent.height
            radius: 2
            color: ui.theme.accentColor
            opacity: root.isOpen ? 1.0 : 0.45
        }

        // Close threshold (hysteresis) and open threshold.
        Rectangle {
            x: parent.width * root.frac(root.model.closeThreshold) - 1
            width: 2
            height: parent.height + 6
            y: -3
            color: ui.theme.fontPrimaryColor
            opacity: 0.4
        }

        Rectangle {
            x: parent.width * root.frac(root.model.threshold) - 1
            width: 2
            height: parent.height + 8
            y: -4
            color: ui.theme.fontPrimaryColor
        }
    }

    StyledTextLabel {
        anchors.left: track.left
        anchors.top: track.bottom
        anchors.topMargin: 6
        text: "-80 dB"
        opacity: 0.6
    }

    StyledTextLabel {
        anchors.right: track.right
        anchors.top: track.bottom
        anchors.topMargin: 6
        text: "0 dB"
        opacity: 0.6
    }

    StyledTextLabel {
        x: track.x + track.width * root.frac(root.model.threshold) - width / 2
        anchors.top: track.bottom
        anchors.topMargin: 6
        text: qsTrc("effects/gate", "Threshold")
    }
}
