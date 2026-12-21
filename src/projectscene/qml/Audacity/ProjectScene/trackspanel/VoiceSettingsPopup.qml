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
import Audacity.UiComponents

import "../voicemidi"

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

            VoiceThresholdMeter {
                Layout.fillWidth: true
                settings: voice
            }
        }

        StyledTextLabel {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignLeft
            elide: Text.ElideRight
            text: voice.correctionSummary
        }

        FlatButton {
            Layout.fillWidth: true
            //: Voice input popup: opens the Voice settings window (key correction, range, sensitivity)
            text: qsTrc("projectscene", "More settings…")
            onClicked: {
                voice.openWindow()
                root.close()
            }
        }

        StyledTextLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1 // wrapped text: its one-line width must not widen the layout
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            maximumLineCount: 3
            color: ui.theme.fontSecondaryColor
            text: voice.status
        }

        StyledTextLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1 // wrapped text: its one-line width must not widen the layout
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            color: ui.theme.fontSecondaryColor
            //: Voice input popup hint: speakers play back into the microphone
            text: qsTrc("projectscene", "Use headphones: speakers feed back into the microphone.")
        }
    }

    // Logs LAYOUT-OVERFLOW if anything sticks out (docs/daw-qml-layout-rules.md)
    LayoutOverflowCheck {
        name: "VoiceSettingsPopup"
        target: content
    }
}
