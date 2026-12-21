/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI (ADR-0030): the Voice settings window. Everything in it applies at once
* and is heard live while singing: key correction (off / a key / picked notes), the range, how fast
* the voice is followed, the threshold and the octave, over a live keyboard.
*/
import QtQuick 2.15
import QtQuick.Layouts 1.15

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene
import Audacity.UiComponents

StyledDialogView {
    id: root

    //: Title of the Voice settings window (voice to MIDI)
    title: qsTrc("projectscene", "Voice settings")

    // Layout rules (docs/daw-qml-layout-rules.md): the body scrolls, the footer with Close is
    // outside it and always shows; the window starts tall enough for everything and can be resized
    contentWidth: 760
    contentHeight: Math.min(content.implicitHeight + footer.implicitHeight + 48, 760)

    modal: false
    resizable: true

    VoiceSettingsModel {
        id: voice
        active: true
    }

    component SectionTitle: StyledTextLabel {
        Layout.fillWidth: true
        Layout.topMargin: 4
        horizontalAlignment: Text.AlignLeft
        font: ui.theme.bodyBoldFont
    }

    component RowLabel: StyledTextLabel {
        Layout.preferredWidth: 110
        horizontalAlignment: Text.AlignLeft
    }

    // − value + with a note name in the middle
    component NoteStepper: RowLayout {
        id: stepper

        property int note: 60
        property string noteName: ""
        property int minNote: 0
        property int maxNote: 127
        property string what: ""
        signal changed(int note)

        spacing: 4

        FlatButton {
            Layout.preferredWidth: 28
            Layout.preferredHeight: 24
            text: "−"
            enabled: stepper.note > stepper.minNote
            //: Voice settings: lower a range end by a semitone; %1 is "Lowest" or "Highest"
            toolTipTitle: qsTrc("projectscene", "%1 note down").arg(stepper.what)
            onClicked: stepper.changed(stepper.note - 1)
        }

        StyledTextLabel {
            Layout.preferredWidth: 40
            horizontalAlignment: Text.AlignHCenter
            font: ui.theme.bodyBoldFont
            text: stepper.noteName
        }

        FlatButton {
            Layout.preferredWidth: 28
            Layout.preferredHeight: 24
            text: "+"
            enabled: stepper.note < stepper.maxNote
            //: Voice settings: raise a range end by a semitone; %1 is "Lowest" or "Highest"
            toolTipTitle: qsTrc("projectscene", "%1 note up").arg(stepper.what)
            onClicked: stepper.changed(stepper.note + 1)
        }

        FlatButton {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 24
            text: "−12"
            enabled: stepper.note - 12 >= stepper.minNote
            //: Voice settings: lower a range end by an octave
            toolTipTitle: qsTrc("projectscene", "Octave down")
            onClicked: stepper.changed(stepper.note - 12)
        }

        FlatButton {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 24
            text: "+12"
            enabled: stepper.note + 12 <= stepper.maxNote
            //: Voice settings: raise a range end by an octave
            toolTipTitle: qsTrc("projectscene", "Octave up")
            onClicked: stepper.changed(stepper.note + 12)
        }
    }

    StyledFlickable {
        id: body

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: footer.top
        anchors.margins: 16
        anchors.bottomMargin: 8
        contentWidth: width
        contentHeight: content.implicitHeight
        clip: true

    ColumnLayout {
        id: content

        width: body.width
        spacing: 10

        // ---- live keyboard
        RowLayout {
            Layout.fillWidth: true

            StyledTextLabel {
                Layout.fillWidth: true
                Layout.preferredWidth: 1 // wrapped text: its one-line width must not widen the layout
                horizontalAlignment: Text.AlignLeft
                color: ui.theme.fontSecondaryColor
                //: Voice settings: hint above the keyboard
                text: qsTrc("projectscene", "Dots mark the notes your voice can play. Click a key to add or remove its note. The red line is the pitch heard.")
                wrapMode: Text.WordWrap
            }

            StyledTextLabel {
                Layout.preferredWidth: 60
                horizontalAlignment: Text.AlignRight
                font: ui.theme.largeBodyBoldFont
                //: Voice settings: no note is playing right now
                text: voice.noteName !== "" ? voice.noteName : qsTrc("projectscene", "–")
            }
        }

        VoiceKeyboard {
            Layout.fillWidth: true
            Layout.preferredHeight: 96
            settings: voice
        }

        // ---- key correction
        SectionTitle {
            //: Voice settings: section that limits which notes the voice plays
            text: qsTrc("projectscene", "Key correction")
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLabel {
                //: Voice settings: which notes the voice may play
                text: qsTrc("projectscene", "Play")
            }

            FlatRadioButtonList {
                Layout.preferredWidth: 360
                model: voice.correctionOptions
                currentValue: voice.correction
                onToggled: function (newValue) {
                    voice.correction = newValue
                }
            }

            Item {
                Layout.fillWidth: true
            }
        }

        // Key: the song's key or a chosen one, and a scale
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: voice.correction === 1

            RowLabel {
                //: Voice settings: the key the notes are moved into
                text: qsTrc("projectscene", "Key")
            }

            CheckBox {
                //: Voice settings: follow the highlighted track's key (else the project's); %1 is that key
                text: qsTrc("projectscene", "The song's key (%1)").arg(voice.songKeyName)
                checked: voice.useSongKey
                onClicked: voice.useSongKey = !checked
            }

            StyledDropdown {
                Layout.preferredWidth: 70
                visible: !voice.useSongKey
                model: voice.tonicOptions
                currentIndex: indexOfValue(voice.keyTonic)
                onActivated: function (index, value) { voice.keyTonic = value }
            }

            Item {
                Layout.fillWidth: true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: voice.correction === 1

            RowLabel {
                //: Voice settings: the scale of the key
                text: qsTrc("projectscene", "Scale")
            }

            StyledDropdown {
                Layout.preferredWidth: 240
                model: voice.scaleOptions
                currentIndex: indexOfValue(voice.scale)
                onActivated: function (index, value) { voice.scale = value }
            }

            Item {
                Layout.fillWidth: true
            }
        }

        // Picked notes: twelve toggles
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            visible: voice.correction === 2

            RowLabel {
                //: Voice settings: the notes picked by hand
                text: qsTrc("projectscene", "Notes")
            }

            Repeater {
                model: ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]

                FlatButton {
                    required property int index
                    required property string modelData

                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 26
                    text: modelData
                    accentButton: ((voice.pickedNotes >> index) & 1) === 1
                    onClicked: voice.togglePickedNote(index)
                }
            }

            Item {
                Layout.preferredWidth: 8
            }

            FlatButton {
                Layout.preferredWidth: 56 // a FlatButton with text is 132 px wide by default
                //: Voice settings: pick every note
                text: qsTrc("projectscene", "All")
                onClicked: voice.setAllPickedNotes(true)
            }

            FlatButton {
                Layout.preferredWidth: 56 // a FlatButton with text is 132 px wide by default
                //: Voice settings: pick no note
                text: qsTrc("projectscene", "None")
                onClicked: voice.setAllPickedNotes(false)
            }

            Item {
                Layout.fillWidth: true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLabel {
                //: Voice settings: the lowest and highest note the voice may play
                text: qsTrc("projectscene", "Range")
            }

            NoteStepper {
                note: voice.lowNote
                noteName: voice.nameOf(voice.lowNote)
                maxNote: 127
                //: Voice settings: the low end of the range
                what: qsTrc("projectscene", "Lowest")
                onChanged: function (n) { voice.setLowNote(n) }
            }

            StyledTextLabel {
                text: "–"
            }

            NoteStepper {
                note: voice.highNote
                noteName: voice.nameOf(voice.highNote)
                minNote: 0
                //: Voice settings: the high end of the range
                what: qsTrc("projectscene", "Highest")
                onChanged: function (n) { voice.setHighNote(n) }
            }

            FlatButton {
                Layout.preferredWidth: 64 // a FlatButton with text is 132 px wide by default
                //: Voice settings: put the range back to C1–C8
                text: qsTrc("projectscene", "Reset")
                onClicked: voice.resetRange()
            }

            Item {
                Layout.fillWidth: true
            }
        }

        StyledTextLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1 // wrapped text: its one-line width must not widen the layout
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            color: ui.theme.fontSecondaryColor
            //: Voice settings: how notes outside the range are handled
            text: qsTrc("projectscene", "A note sung outside the range plays an octave in or out, so it lands in the range.")
        }

        // ---- following
        SectionTitle {
            //: Voice settings: section on how the voice is heard
            text: qsTrc("projectscene", "Listening")
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLabel {
                //: Voice settings: how fast the voice is followed
                text: qsTrc("projectscene", "Sensitivity")
            }

            StyledTextLabel {
                color: ui.theme.fontSecondaryColor
                //: Voice settings: low end of the sensitivity slider (ignores wobbles)
                text: qsTrc("projectscene", "Steady")
            }

            StyledSlider {
                Layout.preferredWidth: 280
                from: 0
                to: 100
                stepSize: 1
                value: voice.sensitivity
                //: Voice settings: accessibility name of the sensitivity slider
                navigation.accessible.name: qsTrc("projectscene", "Voice sensitivity")
                onMoved: voice.sensitivity = Math.round(value)
            }

            StyledTextLabel {
                color: ui.theme.fontSecondaryColor
                //: Voice settings: high end of the sensitivity slider (follows quick runs)
                text: qsTrc("projectscene", "Quick")
            }

            StyledTextLabel {
                Layout.preferredWidth: 44
                horizontalAlignment: Text.AlignRight
                text: voice.sensitivity + "%"
            }

            Item {
                Layout.fillWidth: true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLabel {
                //: Voice settings: the level a sound must pass to play notes
                text: qsTrc("projectscene", "Threshold")
            }

            VoiceThresholdMeter {
                Layout.preferredWidth: 400
                settings: voice
            }

            StyledTextLabel {
                Layout.preferredWidth: 60
                horizontalAlignment: Text.AlignRight
                color: ui.theme.fontSecondaryColor
                //: Voice settings: the threshold level; %1 is a number of decibels (negative)
                text: qsTrc("projectscene", "%1 dB").arg(Math.round(voice.thresholdDb))
            }

            Item {
                Layout.fillWidth: true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLabel {
                //: Voice settings: moves the sung notes by octaves
                text: qsTrc("projectscene", "Octave")
            }

            FlatButton {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 24
                text: "−"
                enabled: voice.octaveShift > -2
                //: Voice settings: play the sung notes an octave lower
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
                //: Voice settings: play the sung notes an octave higher
                toolTipTitle: qsTrc("projectscene", "Octave up")
                onClicked: voice.octaveShift = voice.octaveShift + 1
            }

            Item {
                Layout.fillWidth: true
            }
        }

        // At most N note changes per S seconds (off by default)
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLabel {
                //: Voice settings: limits how often the played note may change
                text: qsTrc("projectscene", "Note changes")
            }

            CheckBox {
                //: Voice settings: turns on the note change limit, followed by "[1] note change per [1.0] s"
                text: qsTrc("projectscene", "Limit to")
                checked: voice.noteLimitEnabled
                onClicked: voice.noteLimitEnabled = !checked
            }

            IncrementalPropertyControl {
                Layout.preferredWidth: 80
                enabled: voice.noteLimitEnabled
                currentValue: voice.noteLimitCount
                minValue: 1
                maxValue: voice.noteLimitMaxCount
                step: 1
                decimals: 0
                //: Voice settings: accessibility name of the number of note changes
                navigation.accessible.name: qsTrc("projectscene", "Note changes")
                onValueEdited: function (newValue) {
                    voice.noteLimitCount = Math.round(newValue)
                }
            }

            StyledTextLabel {
                enabled: voice.noteLimitEnabled
                //: Voice settings: between the number of note changes and the time, e.g. "1 note change per 1.0 s"
                text: voice.noteLimitCount === 1 ? qsTrc("projectscene", "note change per") : qsTrc("projectscene", "note changes per")
            }

            IncrementalPropertyControl {
                Layout.preferredWidth: 100
                enabled: voice.noteLimitEnabled
                currentValue: voice.noteLimitSeconds
                minValue: voice.noteLimitMinSeconds
                maxValue: voice.noteLimitMaxSeconds
                step: 0.1
                decimals: 1
                measureUnitsSymbol: qsTrc("global", "s")
                //: Voice settings: accessibility name of the time the note changes are counted over
                navigation.accessible.name: qsTrc("projectscene", "Time for the note changes")
                onValueEdited: function (newValue) {
                    voice.noteLimitSeconds = newValue
                }
            }

            Item {
                Layout.fillWidth: true
            }
        }

        StyledTextLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1 // wrapped text: its one-line width must not widen the layout
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            color: ui.theme.fontSecondaryColor
            visible: voice.noteLimitEnabled
            //: Voice settings: what the note change limit does
            text: qsTrc("projectscene", "A new note waits until its turn; the note playing holds meanwhile. Stopping to sing still ends the note.")
        }
    }
    }

    // Always visible, whatever the body holds
    RowLayout {
        id: footer

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 16
        spacing: 12

        StyledTextLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1 // wrapped text: its one-line width must not widen the layout
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: ui.theme.fontSecondaryColor
            text: voice.status
        }

        FlatButton {
            //: Voice settings: close the window
            text: qsTrc("global", "Close")
            onClicked: root.hide()
        }
    }

    // Logs LAYOUT-OVERFLOW if anything sticks out (docs/daw-qml-layout-rules.md)
    LayoutOverflowCheck {
        name: "VoiceSettingsDialog body"
        target: content
    }

    LayoutOverflowCheck {
        name: "VoiceSettingsDialog footer"
        target: footer
        checkHeight: true
    }
}
