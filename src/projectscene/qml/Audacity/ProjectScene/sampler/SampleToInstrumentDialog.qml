/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: "Make MIDI instrument from audio" (audio track menu). Turns part of the track into an
 * instrument for MIDI tracks: pitched (one sound on every key) or sliced (a part per key).
 */
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene

StyledDialogView {
    id: root

    property string trackId: ""
    //! From a clip's menu: the clip's range in seconds
    property real clipStart: -1
    property real clipEnd: -1
    //! Editing a saved sampled instrument: the path of its .sf2 (then trackId isn't used)
    property string editPath: ""

    title: (root.editPath !== "" ? qsTrc("projectscene", "Edit sampled instrument")
                                 : qsTrc("projectscene", "Make MIDI instrument from audio"))
           + (sampler.trackName ? " - " + sampler.trackName : "")

    // Wide enough for two label + field pairs per row (2 * (110 + 220) + gaps + margins)
    contentWidth: 760
    contentHeight: content.implicitHeight

    modal: true
    resizable: false

    SampleToInstrumentModel {
        id: sampler
    }

    QtObject {
        id: prv

        property bool created: false
        readonly property int labelWidth: 110
        readonly property int fieldWidth: 220
        readonly property bool sliced: sampler.mode === 1
    }

    Component.onCompleted: {
        if (root.editPath !== "") {
            sampler.loadSaved(root.editPath)
        } else {
            sampler.load(parseInt(root.trackId), root.clipStart, root.clipEnd)
        }
    }

    onClosed: {
        if (!prv.created) {
            sampler.cancel()
        }
    }

    component SectionTitle: StyledTextLabel {
        Layout.fillWidth: true
        Layout.topMargin: 4
        horizontalAlignment: Text.AlignLeft
        font: ui.theme.bodyBoldFont
    }

    component FieldLabel: StyledTextLabel {
        Layout.preferredWidth: prv.labelWidth
        horizontalAlignment: Text.AlignLeft
        wrapMode: Text.WordWrap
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

            // ---- where to sample from
            SectionTitle {
                text: qsTrc("projectscene", "Sample from")
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                FlatRadioButtonList {
                    Layout.fillWidth: true
                    model: sampler.sourceOptions
                    currentValue: sampler.source
                    onToggled: function (newValue) {
                        sampler.source = newValue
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
                    currentValue: sampler.rangeStart
                    minValue: sampler.viewStart
                    maxValue: sampler.viewEnd
                    step: 0.01
                    decimals: 3
                    measureUnitsSymbol: qsTrc("global", "s")
                    navigation.accessible.name: qsTrc("projectscene", "Start")
                    onValueEdited: function (newValue) {
                        sampler.rangeStart = newValue
                    }
                }

                StyledTextLabel {
                    text: "–"
                }

                IncrementalPropertyControl {
                    Layout.preferredWidth: 110
                    currentValue: sampler.rangeEnd
                    minValue: sampler.viewStart
                    maxValue: sampler.viewEnd
                    step: 0.01
                    decimals: 3
                    measureUnitsSymbol: qsTrc("global", "s")
                    navigation.accessible.name: qsTrc("projectscene", "End")
                    onValueEdited: function (newValue) {
                        sampler.rangeEnd = newValue
                    }
                }

                Item {
                    Layout.fillWidth: true
                }
            }

            SampleRangeView {
                Layout.fillWidth: true
                peaks: sampler.peaks
                peakProvider: function (start, end, buckets) { return sampler.peaksFor(start, end, buckets) }
                viewStart: sampler.viewStart
                viewEnd: sampler.viewEnd
                rangeStart: sampler.rangeStart
                rangeEnd: sampler.rangeEnd
                sliceTimes: sampler.sliceTimes
                loopStart: !prv.sliced && sampler.loop ? sampler.loopStart : -1

                onRangeStartMoved: function (t) { sampler.rangeStart = t }
                onRangeEndMoved: function (t) { sampler.rangeEnd = t }
                onRangeDrawn: function (s, e) {
                    sampler.rangeStart = s
                    sampler.rangeEnd = e
                }
            }

            StyledTextLabel {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                opacity: 0.7
                text: qsTrc("projectscene", "Drag the edges of the highlighted range, or drag across the waveform to pick a new one (up to %1 s). Scroll the wheel to zoom, Shift+wheel to move along.").arg(sampler.maxLength)
            }

            SeparatorLine {
                Layout.fillWidth: true
            }

            // ---- how the keys play it
            SectionTitle {
                text: qsTrc("projectscene", "How the keys play it")
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                FlatRadioButtonList {
                    Layout.preferredWidth: 220
                    model: sampler.modeOptions
                    currentValue: sampler.mode
                    onToggled: function (newValue) {
                        sampler.mode = newValue
                    }
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    opacity: 0.8
                    text: prv.sliced
                          ? qsTrc("projectscene", "Each key plays a different part of the sound, at its own pitch: like chopping a loop onto drum pads.")
                          : qsTrc("projectscene", "Every key plays the whole sound, higher or lower: like a classic sampler.")
                }
            }

            // Pitched options
            GridLayout {
                Layout.fillWidth: true
                visible: !prv.sliced
                columns: 4
                columnSpacing: 12
                rowSpacing: 8

                FieldLabel {
                    text: qsTrc("projectscene", "Root note")
                }
                StyledDropdown {
                    Layout.preferredWidth: prv.fieldWidth
                    model: sampler.rootKeys
                    currentIndex: indexOfValue(sampler.rootKey)
                    onActivated: function (index, value) {
                        sampler.rootKey = value
                    }
                }

                FieldLabel {
                    text: qsTrc("projectscene", "Release")
                }
                IncrementalPropertyControl {
                    Layout.preferredWidth: 110
                    currentValue: sampler.release
                    minValue: 0
                    maxValue: 10
                    step: 0.05
                    decimals: 2
                    measureUnitsSymbol: qsTrc("global", "s")
                    onValueEdited: function (newValue) {
                        sampler.release = newValue
                    }
                }

                CheckBox {
                    Layout.columnSpan: 2
                    text: qsTrc("projectscene", "Loop while the key is held")
                    checked: sampler.loop
                    onClicked: sampler.loop = !checked
                }

                FieldLabel {
                    text: qsTrc("projectscene", "Loop from")
                    enabled: sampler.loop
                }
                IncrementalPropertyControl {
                    Layout.preferredWidth: 110
                    enabled: sampler.loop
                    currentValue: Math.round(sampler.loopStart * 100)
                    minValue: 0
                    maxValue: 95
                    step: 5
                    decimals: 0
                    measureUnitsSymbol: "%"
                    onValueEdited: function (newValue) {
                        sampler.loopStart = newValue / 100
                    }
                }
            }

            // Sliced options
            GridLayout {
                Layout.fillWidth: true
                visible: prv.sliced
                columns: 4
                columnSpacing: 12
                rowSpacing: 8

                FieldLabel {
                    text: qsTrc("projectscene", "Slice")
                }
                StyledDropdown {
                    Layout.preferredWidth: prv.fieldWidth
                    model: sampler.sliceMethodOptions
                    currentIndex: indexOfValue(sampler.sliceMethod)
                    onActivated: function (index, value) {
                        sampler.sliceMethod = value
                    }
                }

                FieldLabel {
                    text: sampler.sliceMethod === 0 ? qsTrc("projectscene", "Slices")
                                                  : sampler.sliceMethod === 1 ? qsTrc("projectscene", "Every")
                                                                            : qsTrc("projectscene", "Sensitivity")
                }
                Item {
                    Layout.preferredWidth: prv.fieldWidth
                    implicitHeight: 30

                    IncrementalPropertyControl {
                        width: 110
                        visible: sampler.sliceMethod === 0
                        currentValue: sampler.sliceCount
                        minValue: 1
                        maxValue: 128
                        step: 1
                        decimals: 0
                        onValueEdited: function (newValue) {
                            sampler.sliceCount = newValue
                        }
                    }
                    StyledDropdown {
                        width: parent.width
                        visible: sampler.sliceMethod === 1
                        model: sampler.gridOptions
                        currentIndex: indexOfValue(sampler.gridBeats)
                        onActivated: function (index, value) {
                            sampler.gridBeats = value
                        }
                    }
                    IncrementalPropertyControl {
                        width: 110
                        visible: sampler.sliceMethod === 2
                        currentValue: Math.round(sampler.sensitivity * 100)
                        minValue: 0
                        maxValue: 100
                        step: 5
                        decimals: 0
                        measureUnitsSymbol: "%"
                        onValueEdited: function (newValue) {
                            sampler.sensitivity = newValue / 100
                        }
                    }
                }

                FieldLabel {
                    text: qsTrc("projectscene", "First slice on")
                }
                StyledDropdown {
                    Layout.preferredWidth: prv.fieldWidth
                    model: sampler.firstKeyOptions
                    currentIndex: indexOfValue(sampler.firstKey)
                    onActivated: function (index, value) {
                        sampler.firstKey = value
                    }
                }

                FieldLabel {
                    text: qsTrc("projectscene", "Each slice")
                }
                StyledDropdown {
                    Layout.preferredWidth: prv.fieldWidth
                    model: sampler.sliceEndOptions
                    currentIndex: indexOfValue(sampler.sliceEnd)
                    onActivated: function (index, value) {
                        sampler.sliceEnd = value
                    }
                }

                CheckBox {
                    Layout.columnSpan: 4
                    text: qsTrc("projectscene", "Play the whole slice even after the key is let go (one-shot)")
                    checked: sampler.oneShot
                    onClicked: sampler.oneShot = !checked
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                CheckBox {
                    text: qsTrc("projectscene", "Normalize")
                    checked: sampler.normalize
                    onClicked: sampler.normalize = !checked
                }

                FieldLabel {
                    Layout.leftMargin: 12
                    Layout.preferredWidth: -1
                    text: qsTrc("projectscene", "Volume")
                }

                IncrementalPropertyControl {
                    Layout.preferredWidth: 110
                    currentValue: sampler.gainDb
                    minValue: sampler.minGainDb
                    maxValue: sampler.maxGainDb
                    step: 0.5
                    decimals: 1
                    measureUnitsSymbol: qsTrc("global", "dB")
                    navigation.accessible.name: qsTrc("projectscene", "Volume")
                    onValueEdited: function (newValue) {
                        sampler.gainDb = newValue
                    }
                }

                StyledTextLabel {
                    readonly property bool clips: sampler.peakDb > 0.05
                    visible: sampler.peakDb > -199
                    color: clips ? "#e5484d" : ui.theme.fontPrimaryColor
                    opacity: clips ? 1 : 0.7
                    text: clips
                          //: Sampler dialog: the instrument's loudest point is above 0 dB, so it will distort; %1 is e.g. "+2.5"
                          ? qsTrc("projectscene", "Peak %1 dB: too loud, it will distort").arg("+" + sampler.peakDb.toFixed(1))
                          //: Sampler dialog: the instrument's loudest point, e.g. "Peak -1.0 dB"
                          : qsTrc("projectscene", "Peak %1 dB").arg(sampler.peakDb.toFixed(1))
                }

                CheckBox {
                    visible: sampler.isStereo
                    text: qsTrc("projectscene", "Keep stereo")
                    checked: sampler.keepStereo
                    onClicked: sampler.keepStereo = !checked
                }
            }

            SeparatorLine {
                Layout.fillWidth: true
            }

            // ---- preview
            SectionTitle {
                text: qsTrc("projectscene", "Try it")
            }

            StyledTextLabel {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                text: sampler.summary + (sampler.previewing ? "  ·  " + qsTrc("projectscene", "Click the keys or play your MIDI keyboard.") : "")
            }

            PreviewKeyboard {
                Layout.fillWidth: true
                // Show where the slices are, else around middle C
                firstKey: prv.sliced ? Math.max(0, Math.min(84, sampler.lowKey - sampler.lowKey % 12)) : 48
                octaves: 3
                lowKey: sampler.lowKey
                highKey: sampler.highKey
                keyName: function (key) { return sampler.keyName(key) }
                enabled: sampler.previewing

                onNoteOn: function (key) { sampler.previewNote(key, true) }
                onNoteOff: function (key) { sampler.previewNote(key, false) }
            }

            SeparatorLine {
                Layout.fillWidth: true
            }

            // ---- saving
            SectionTitle {
                text: qsTrc("projectscene", "Save as")
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 4
                columnSpacing: 12
                rowSpacing: 8

                FieldLabel {
                    text: qsTrc("projectscene", "Name")
                }
                TextInputField {
                    Layout.preferredWidth: prv.fieldWidth
                    currentText: sampler.name
                    onTextChanged: function (newTextValue) {
                        sampler.name = newTextValue
                    }
                }

                FieldLabel {
                    text: qsTrc("projectscene", "Category")
                }
                StyledDropdown {
                    Layout.preferredWidth: prv.fieldWidth
                    model: sampler.categories
                    currentIndex: sampler.categoryIndex
                    onActivated: function (index, value) {
                        sampler.categoryIndex = index
                    }
                }

                Item {
                    Layout.columnSpan: 2
                    Layout.preferredHeight: 1
                }

                FieldLabel {
                    visible: sampler.isNewCategory
                    text: qsTrc("projectscene", "Folder name")
                }
                TextInputField {
                    Layout.preferredWidth: prv.fieldWidth
                    visible: sampler.isNewCategory
                    currentText: sampler.newCategoryName
                    hint: qsTrc("projectscene", "e.g. Vocal chops")
                    onTextChanged: function (newTextValue) {
                        sampler.newCategoryName = newTextValue
                    }
                }
            }

            CheckBox {
                visible: !sampler.editing
                text: qsTrc("projectscene", "Add a MIDI track that plays it")
                checked: sampler.newMidiTrack
                onClicked: sampler.newMidiTrack = !checked
            }

            StyledTextLabel {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                opacity: 0.7
                text: sampler.editing
                      ? qsTrc("projectscene", "Saving replaces the instrument: every track and project that uses it plays the new sound.")
                      : qsTrc("projectscene", "It will also be in every MIDI track's instrument picker, under its category.")
            }

            StyledTextLabel {
                Layout.fillWidth: true
                visible: sampler.errorText !== ""
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                color: "#e5484d"
                text: sampler.errorText
            }
        }

        SeparatorLine {}

        ButtonBox {
            Layout.fillWidth: true
            Layout.margins: 12

            navigationPanel.section: root.navigationSection
            navigationPanel.order: 100

            FlatButton {
                text: qsTrc("global", "Cancel")
                buttonRole: ButtonBoxModel.RejectRole
                buttonId: ButtonBoxModel.Cancel
                isNarrow: true

                onClicked: {
                    root.reject()
                }
            }

            FlatButton {
                text: sampler.editing ? qsTrc("projectscene", "Save changes") : qsTrc("projectscene", "Create instrument")
                buttonRole: ButtonBoxModel.AcceptRole
                buttonId: ButtonBoxModel.Ok
                accentButton: true
                enabled: sampler.previewing

                onClicked: {
                    if (sampler.create()) {
                        prv.created = true
                        root.accept()
                    }
                }
            }
        }
    }
}
