/*
* Audacity: A Digital Audio Editor
*
* daw/main: Voice settings of a MIDI track (ADR-0030): kept to three rows on purpose.
*/
import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQuick.Controls 2.15

import Muse.UiComponents
import Muse.Ui 1.0

import Audacity.ProjectScene 1.0

StyledPopupView {
    id: root

    contentWidth: 260
    contentHeight: content.implicitHeight
    margins: 12

    VoiceSettingsModel {
        id: voice
        active: root.isOpened
    }

    ColumnLayout {
        id: content

        width: root.contentWidth
        spacing: 10

        // Octave: − / + (hum low, play a lead high)
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            StyledTextLabel {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                //: Voice input popup: row that moves the sung notes by octaves
                text: qsTrc("projectscene", "Octave")
            }

            FlatButton {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 24
                text: "−"
                enabled: voice.octaveShift > -2
                //: Voice input popup: play the sung notes an octave lower
                toolTipTitle: qsTrc("projectscene", "Octave down")
                onClicked: voice.octaveShift = voice.octaveShift - 1
            }

            StyledTextLabel {
                Layout.preferredWidth: 28
                horizontalAlignment: Text.AlignHCenter
                text: voice.octaveShift > 0 ? "+" + voice.octaveShift : String(voice.octaveShift)
            }

            FlatButton {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 24
                text: "+"
                enabled: voice.octaveShift < 2
                //: Voice input popup: play the sung notes an octave higher
                toolTipTitle: qsTrc("projectscene", "Octave up")
                onClicked: voice.octaveShift = voice.octaveShift + 1
            }
        }

        // Threshold: the slider handle sits on the live level meter
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true

                StyledTextLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    //: Voice input popup: the level a sound must pass to play notes (slider over a level meter)
                    text: qsTrc("projectscene", "Threshold")
                }

                StyledTextLabel {
                    color: ui.theme.fontSecondaryColor
                    //: Voice input popup: the threshold level; %1 is a number of decibels (negative)
                    text: qsTrc("projectscene", "%1 dB").arg(Math.round(voice.thresholdDb))
                }

                Item {
                    Layout.preferredWidth: 8
                }

                StyledTextLabel {
                    font: ui.theme.bodyBoldFont
                    //: Voice input popup: no note is heard right now
                    text: voice.noteName !== "" ? voice.noteName : qsTrc("projectscene", "–")
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 24

                Rectangle {
                    id: meter

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    height: 6
                    radius: 3
                    color: ui.theme.buttonColor

                    Rectangle {
                        width: parent.width * voice.level
                        height: parent.height
                        radius: 3
                        color: voice.level >= (voice.thresholdDb - voice.meterFloorDb) / -voice.meterFloorDb
                               ? ui.theme.accentColor : ui.theme.fontSecondaryColor
                        opacity: 0.8
                    }

                }

                StyledSlider {
                    anchors.fill: parent
                    fillBackground: false
                    // Same range as the meter, so the handle sits on the level it stands for;
                    // 1 dB steps (also with the mouse wheel and arrow keys)
                    from: voice.meterFloorDb
                    to: 0
                    stepSize: 1
                    // The handle is the threshold on the level meter: louder than it plays notes
                    value: voice.thresholdDb
                    //: Voice input popup: accessibility name of the threshold slider
                    navigation.accessible.name: qsTrc("projectscene", "Voice threshold")
                    onMoved: voice.thresholdDb = value
                }
            }
        }

        StyledTextLabel {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            maximumLineCount: 3
            color: ui.theme.fontSecondaryColor
            text: voice.status
        }

        StyledTextLabel {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            color: ui.theme.fontSecondaryColor
            //: Voice input popup hint: speakers play back into the microphone
            text: qsTrc("projectscene", "Use headphones: speakers feed back into the microphone.")
        }
    }
}
