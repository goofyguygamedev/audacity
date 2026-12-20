/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: "Convert to MIDI" (audio track and clip menus): writes down the melody, bass, chords or
 * drums heard in the audio as a new MIDI track.
 */
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene

import "../sampler"

StyledDialogView {
    id: root

    property string trackId: ""
    //! From a clip's menu: the clip's range in seconds
    property real clipStart: -1
    property real clipEnd: -1

    title: qsTrc("projectscene", "Convert to MIDI") + (converter.trackName ? " - " + converter.trackName : "")

    contentWidth: 680
    contentHeight: content.implicitHeight

    modal: true
    resizable: false

    ConvertToMidiModel {
        id: converter

        onConverted: root.accept()
    }

    QtObject {
        id: prv

        readonly property int labelWidth: 110
        readonly property int onAudioBeat: 0
    }

    Component.onCompleted: converter.load(parseInt(root.trackId), root.clipStart, root.clipEnd)

    onClosed: converter.cancel()

    component FieldLabel: StyledTextLabel {
        Layout.preferredWidth: prv.labelWidth
        horizontalAlignment: Text.AlignLeft
        wrapMode: Text.WordWrap
    }

    component Hint: StyledTextLabel {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.leftMargin: prv.labelWidth + 8
        horizontalAlignment: Text.AlignLeft
        wrapMode: Text.WordWrap
        opacity: 0.7
    }

    ColumnLayout {
        id: content

        anchors.left: parent.left
        anchors.right: parent.right
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            spacing: 10
            enabled: !converter.running

            // ---- what to listen to
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                FieldLabel {
                    text: qsTrc("projectscene", "Convert")
                }

                FlatRadioButtonList {
                    Layout.fillWidth: true
                    model: converter.sourceOptions
                    currentValue: converter.source
                    onToggled: function (newValue) {
                        converter.source = newValue
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                FieldLabel {
                    text: qsTrc("projectscene", "Range")
                }

                IncrementalPropertyControl {
                    Layout.preferredWidth: 110
                    currentValue: converter.rangeStart
                    minValue: converter.viewStart
                    maxValue: converter.viewEnd
                    step: 0.1
                    decimals: 2
                    measureUnitsSymbol: qsTrc("global", "s")
                    navigation.accessible.name: qsTrc("projectscene", "Start")
                    onValueEdited: function (newValue) {
                        converter.rangeStart = newValue
                    }
                }

                StyledTextLabel {
                    text: "–"
                }

                IncrementalPropertyControl {
                    Layout.preferredWidth: 110
                    currentValue: converter.rangeEnd
                    minValue: converter.viewStart
                    maxValue: converter.viewEnd
                    step: 0.1
                    decimals: 2
                    measureUnitsSymbol: qsTrc("global", "s")
                    navigation.accessible.name: qsTrc("projectscene", "End")
                    onValueEdited: function (newValue) {
                        converter.rangeEnd = newValue
                    }
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    horizontalAlignment: Text.AlignLeft
                    opacity: 0.7
                    visible: converter.viewEnd - converter.viewStart > converter.maxMinutes * 60
                    //: "Convert to MIDI" dialog: longest range, %1 is a number of minutes
                    text: qsTrc("projectscene", "Up to %1 minutes at once").arg(converter.maxMinutes)
                }
            }

            SampleRangeView {
                Layout.fillWidth: true
                peaks: converter.peaks
                peakProvider: function (start, end, buckets) { return converter.peaksFor(start, end, buckets) }
                viewStart: converter.viewStart
                viewEnd: converter.viewEnd
                rangeStart: converter.rangeStart
                rangeEnd: converter.rangeEnd

                onRangeStartMoved: function (t) { converter.rangeStart = t }
                onRangeEndMoved: function (t) { converter.rangeEnd = t }
                onRangeDrawn: function (s, e) {
                    // The edge that moves away first, so the range never turns inside out on the way
                    if (s > converter.rangeEnd) {
                        converter.rangeEnd = e
                        converter.rangeStart = s
                    } else {
                        converter.rangeStart = s
                        converter.rangeEnd = e
                    }
                }
            }

            // ---- what it holds
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                FieldLabel {
                    text: qsTrc("projectscene", "Listen for")
                }

                FlatRadioButtonList {
                    Layout.fillWidth: true
                    model: converter.partOptions
                    currentValue: converter.part
                    onToggled: function (newValue) {
                        converter.part = newValue
                    }
                }
            }

            Hint {
                text: converter.partHint
            }

            // ---- timing
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                FieldLabel {
                    text: qsTrc("projectscene", "Note timing")
                }

                FlatRadioButtonList {
                    Layout.fillWidth: true
                    model: converter.timingOptions
                    currentValue: converter.timing
                    onToggled: function (newValue) {
                        converter.timing = newValue
                    }
                }
            }

            Hint {
                text: converter.timingHint
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: prv.labelWidth + 8
                spacing: 12
                visible: converter.timing === prv.onAudioBeat

                CheckBox {
                    text: qsTrc("projectscene", "Detect the tempo")
                    checked: converter.detectTempo
                    onClicked: converter.detectTempo = !checked
                }

                IncrementalPropertyControl {
                    Layout.preferredWidth: 130
                    enabled: !converter.detectTempo
                    currentValue: converter.tempo
                    minValue: 30
                    maxValue: 300
                    step: 1
                    decimals: 2
                    measureUnitsSymbol: qsTrc("projectscene", "BPM")
                    navigation.accessible.name: qsTrc("projectscene", "Tempo of the audio")
                    onValueEdited: function (newValue) {
                        converter.tempo = newValue
                    }
                }

                Item {
                    Layout.fillWidth: true
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                FieldLabel {
                    text: qsTrc("projectscene", "Sensitivity")
                }

                IncrementalPropertyControl {
                    Layout.preferredWidth: 110
                    currentValue: converter.sensitivity
                    minValue: 0
                    maxValue: 100
                    step: 5
                    decimals: 0
                    measureUnitsSymbol: "%"
                    navigation.accessible.name: qsTrc("projectscene", "Sensitivity")
                    onValueEdited: function (newValue) {
                        converter.sensitivity = newValue
                    }
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    text: qsTrc("projectscene", "Higher finds quieter notes, and more wrong ones.")
                }
            }

            SeparatorLine {
                Layout.fillWidth: true
            }

            StyledTextLabel {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                text: qsTrc("projectscene", "Works best when the audio holds only that part. In a full song, the other instruments get in the way.")
            }

            StyledTextLabel {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                visible: converter.errorText !== ""
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                color: "#e5484d"
                text: converter.errorText
            }
        }

        ProgressBar {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 12
            Layout.preferredHeight: 24
            visible: converter.running
            value: converter.progress
            progressStatus: qsTrc("projectscene", "Listening… %1%").arg(Math.round(converter.progress * 100))
        }

        SeparatorLine {}

        ButtonBox {
            Layout.fillWidth: true
            Layout.margins: 12

            navigationPanel.section: root.navigationSection
            navigationPanel.order: 100

            FlatButton {
                text: converter.running ? qsTrc("projectscene", "Stop") : qsTrc("global", "Cancel")
                buttonRole: ButtonBoxModel.RejectRole
                buttonId: ButtonBoxModel.Cancel
                isNarrow: true

                onClicked: {
                    if (converter.running) {
                        converter.cancel()
                    } else {
                        root.reject()
                    }
                }
            }

            FlatButton {
                text: qsTrc("projectscene", "Convert")
                buttonRole: ButtonBoxModel.AcceptRole
                buttonId: ButtonBoxModel.Ok
                accentButton: true
                enabled: converter.canConvert

                onClicked: converter.convert()
            }
        }
    }
}
