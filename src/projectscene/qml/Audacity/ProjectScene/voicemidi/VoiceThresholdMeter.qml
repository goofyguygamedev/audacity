/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI (ADR-0030): the threshold slider, its handle on the live level meter.
*/
import QtQuick 2.15

import Muse.UiComponents
import Muse.Ui 1.0

import Audacity.ProjectScene 1.0

Item {
    id: root

    required property VoiceSettingsModel settings

    implicitHeight: 24

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        height: 6
        radius: 3
        color: ui.theme.buttonColor

        Rectangle {
            width: parent.width * root.settings.level
            height: parent.height
            radius: 3
            color: root.settings.level >= (root.settings.thresholdDb - root.settings.meterFloorDb) / -root.settings.meterFloorDb
                   ? ui.theme.accentColor : ui.theme.fontSecondaryColor
            opacity: 0.8
        }
    }

    StyledSlider {
        anchors.fill: parent
        fillBackground: false
        // Same range as the meter, so the handle sits on the level it stands for;
        // 1 dB steps (also with the mouse wheel and arrow keys)
        from: root.settings.meterFloorDb
        to: 0
        stepSize: 1
        // The handle is the threshold on the level meter: louder than it plays notes
        value: root.settings.thresholdDb
        //: Voice settings: accessibility name of the threshold slider
        navigation.accessible.name: qsTrc("projectscene", "Voice threshold")
        onMoved: root.settings.thresholdDb = value
    }
}
