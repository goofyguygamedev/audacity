/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: "Create random song" (Tracks menu, project toolbar, add-track popup): options on the left,
 * a live blueprint of the song they make on the right (ADR-0023)
 */
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene

StyledDialogView {
    id: root

    title: qsTrc("projectscene", "Create random song")

    contentWidth: 1000
    contentHeight: 660

    modal: false
    resizable: false

    // One colour per part (drums, percussion, bass, chords, pad, lead, counter melody, arp, drone)
    readonly property var partColors: ["#e5484d", "#f08c4a", "#3e63dd", "#30a46c", "#8e4ec6", "#ffb224", "#d6409f", "#12a594", "#7c8db0"]

    RandomSongModel {
        id: song
    }

    Component.onCompleted: song.load()

    NavigationPanel {
        id: navPanel
        name: "RandomSongOptions"
        section: root.navigationSection
        order: 1
        direction: NavigationPanel.Vertical
    }

    component FieldLabel: StyledTextLabel {
        Layout.preferredWidth: 92
        horizontalAlignment: Text.AlignLeft
        wrapMode: Text.WordWrap
        opacity: 0.85
    }

    component GroupTitle: StyledTextLabel {
        Layout.fillWidth: true
        Layout.topMargin: 10
        horizontalAlignment: Text.AlignLeft
        font: ui.theme.bodyBoldFont
    }

    component OptionDropdown: StyledDropdown {
        property string current
        Layout.fillWidth: true
        currentIndex: indexOfValue(current)
        navigation.panel: navPanel
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ---- the song: title, summary, a new idea
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            Layout.bottomMargin: 10
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                StyledTextLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    font: ui.theme.headerBoldFont
                    elide: Text.ElideRight
                    text: song.planOk ? "“" + song.title + "”" : qsTrc("projectscene", "No song with these options")
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    color: song.planOk ? ui.theme.fontPrimaryColor : "#e5484d"
                    text: song.planOk ? song.summary : song.planError
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    visible: song.planOk
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    opacity: 0.65
                    text: song.details
                }
            }

            FlatButton {
                Layout.alignment: Qt.AlignTop
                icon: IconCode.UPDATE
                orientation: Qt.Horizontal
                //: Random song panel: the same options, another song (a new seed)
                text: qsTrc("projectscene", "New idea")
                toolTipTitle: qsTrc("projectscene", "Another song with the same options")
                navigation.panel: navPanel
                navigation.order: 0
                onClicked: song.reroll()
            }
        }

        SeparatorLine {}

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // ---- options
            StyledFlickable {
                id: optionsView

                Layout.preferredWidth: 360
                Layout.fillHeight: true
                contentHeight: options.implicitHeight + 28
                clip: true

                ColumnLayout {
                    id: options

                    x: 16
                    y: 10
                    width: optionsView.width - 32
                    spacing: 6

                    GroupTitle {
                        Layout.topMargin: 0
                        text: qsTrc("projectscene", "Style")
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 6

                        FieldLabel { text: qsTrc("projectscene", "Genre") }
                        OptionDropdown {
                            model: song.genreOptions
                            current: song.genre
                            onActivated: function (index, value) { song.genre = value }
                        }

                        FieldLabel {
                            //: Random song panel: mix some parts from a second genre
                            text: qsTrc("projectscene", "Blend with")
                        }
                        OptionDropdown {
                            model: song.blendOptions
                            current: song.blendGenre
                            onActivated: function (index, value) { song.blendGenre = value }
                        }

                        FieldLabel { text: qsTrc("projectscene", "Mood") }
                        StyledDropdown {
                            Layout.fillWidth: true
                            model: song.moodOptions
                            currentIndex: indexOfValue(song.mood)
                            navigation.panel: navPanel
                            onActivated: function (index, value) { song.mood = value }
                        }
                    }

                    GroupTitle { text: qsTrc("projectscene", "Song") }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 6

                        FieldLabel {
                            //: Random song panel: the order of sections (intro, verse, chorus…)
                            text: qsTrc("projectscene", "Shape")
                        }
                        StyledDropdown {
                            Layout.fillWidth: true
                            model: song.formOptions
                            currentIndex: indexOfValue(song.form)
                            navigation.panel: navPanel
                            onActivated: function (index, value) { song.form = value }
                        }

                        FieldLabel { text: qsTrc("projectscene", "Length") }
                        StyledDropdown {
                            Layout.fillWidth: true
                            model: song.lengthOptions
                            currentIndex: indexOfValue(song.length)
                            navigation.panel: navPanel
                            onActivated: function (index, value) { song.length = value }
                        }

                        FieldLabel { text: qsTrc("projectscene", "Tempo") }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            enabled: !song.useProjectMusic

                            CheckBox {
                                //: Random song panel: let the genre choose the tempo
                                text: qsTrc("projectscene", "Pick one")
                                checked: song.tempo === 0
                                navigation.panel: navPanel
                                onClicked: song.tempo = checked ? 120 : 0
                            }

                            IncrementalPropertyControl {
                                Layout.preferredWidth: 100
                                enabled: song.tempo !== 0
                                currentValue: song.tempo === 0 ? 120 : song.tempo
                                minValue: 30
                                maxValue: 300
                                step: 1
                                decimals: 0
                                measureUnitsSymbol: qsTrc("projectscene", "BPM")
                                onValueEdited: function (newValue) { song.tempo = newValue }
                            }
                        }

                        FieldLabel { text: qsTrc("projectscene", "Key") }
                        StyledDropdown {
                            Layout.fillWidth: true
                            model: song.keyOptions
                            currentIndex: indexOfValue(song.key)
                            navigation.panel: navPanel
                            onActivated: function (index, value) { song.key = value }
                        }
                    }

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTrc("projectscene", "Keep the project's tempo and key")
                        checked: song.useProjectMusic
                        navigation.panel: navPanel
                        onClicked: song.useProjectMusic = !checked
                    }

                    StyledTextLabel {
                        Layout.fillWidth: true
                        Layout.leftMargin: 26
                        horizontalAlignment: Text.AlignLeft
                        opacity: 0.6
                        //: Random song panel; %1 is the project's tempo, key and time signature
                        text: qsTrc("projectscene", "Now: %1").arg(song.projectSummary)
                    }

                    GroupTitle { text: qsTrc("projectscene", "Band") }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 6

                        FieldLabel { text: qsTrc("projectscene", "Tracks") }
                        StyledDropdown {
                            Layout.fillWidth: true
                            model: song.trackCountOptions
                            currentIndex: indexOfValue(song.trackCount)
                            navigation.panel: navPanel
                            onActivated: function (index, value) { song.trackCount = value }
                        }

                        FieldLabel { text: qsTrc("projectscene", "Instruments") }
                        StyledDropdown {
                            Layout.fillWidth: true
                            model: song.soundOptions
                            currentIndex: indexOfValue(song.sounds)
                            navigation.panel: navPanel
                            onActivated: function (index, value) { song.sounds = value }
                        }
                    }

                    StyledTextLabel {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignLeft
                        opacity: 0.85
                        //: Random song panel: above toggle buttons for drums, bass, chords…
                        text: qsTrc("projectscene", "Parts it may use")
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 6

                        Repeater {
                            model: song.partOptions

                            FlatButton {
                                id: partButton

                                readonly property bool on: (song.parts & (1 << modelData.value)) !== 0

                                height: 28
                                accentButton: on
                                navigation.panel: navPanel
                                contentItem: Row {
                                    spacing: 6
                                    leftPadding: 8
                                    rightPadding: 8

                                    Rectangle {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 8
                                        height: 8
                                        radius: 4
                                        color: root.partColors[modelData.value]
                                        opacity: partButton.on ? 1 : 0.35
                                    }

                                    StyledTextLabel {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData.text
                                    }
                                }
                                onClicked: song.togglePart(modelData.value)
                            }
                        }
                    }

                    GroupTitle { text: qsTrc("projectscene", "Extras") }

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTrc("projectscene", "Humanize (vary how hard notes are played)")
                        checked: song.humanize
                        navigation.panel: navPanel
                        onClicked: song.humanize = !checked
                    }

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTrc("projectscene", "Fade in and out")
                        checked: song.fades
                        navigation.panel: navPanel
                        onClicked: song.fades = !checked
                    }

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTrc("projectscene", "Label the sections (on a label track)")
                        checked: song.sectionLabels
                        navigation.panel: navPanel
                        onClicked: song.sectionLabels = !checked
                    }

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTrc("projectscene", "Start at the play position (else at bar 1)")
                        checked: song.startAtPlayPosition
                        navigation.panel: navPanel
                        onClicked: song.startAtPlayPosition = !checked
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        spacing: 8

                        FieldLabel {
                            //: Random song panel: the number that makes a song; the same number makes the same song
                            text: qsTrc("projectscene", "Seed")
                        }

                        IncrementalPropertyControl {
                            // a fixed width: filling the row made the layout rearrange itself in a loop
                            Layout.preferredWidth: 160
                            currentValue: song.seed
                            minValue: 1
                            maxValue: 999999999
                            step: 1
                            decimals: 0
                            onValueEdited: function (newValue) { song.seed = newValue }
                        }
                    }

                    FlatButton {
                        Layout.topMargin: 6
                        text: qsTrc("projectscene", "Reset options")
                        navigation.panel: navPanel
                        onClicked: song.resetOptions()
                    }
                }
            }

            SeparatorLine {
                orientation: Qt.Vertical
            }

            // ---- the blueprint
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 16
                spacing: 8

                Item {
                    id: blueprint

                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    readonly property real nameWidth: 150
                    readonly property real headerHeight: 30
                    readonly property real laneWidth: Math.max(1, width - nameWidth)
                    readonly property real barWidth: song.totalBars > 0 ? laneWidth / song.totalBars : 0
                    readonly property real rowHeight: Math.min(40, Math.max(18, (height - headerHeight - 4) / Math.max(1, song.tracks.length)))
                    property string hoverText: ""

                    StyledTextLabel {
                        visible: !song.planOk
                        anchors.centerIn: parent
                        width: parent.width * 0.7
                        wrapMode: Text.WordWrap
                        opacity: 0.7
                        text: song.planError
                    }

                    // Sections, with a bar for how loud each one is
                    Repeater {
                        model: song.planOk ? song.sections : []

                        Rectangle {
                            x: blueprint.nameWidth + modelData.startBar * blueprint.barWidth
                            y: 0
                            width: Math.max(1, modelData.bars * blueprint.barWidth - 2)
                            height: blueprint.headerHeight - 4
                            radius: 3
                            color: ui.theme.buttonColor

                            StyledTextLabel {
                                anchors.fill: parent
                                anchors.leftMargin: 4
                                anchors.rightMargin: 4
                                anchors.bottomMargin: 4
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                                text: modelData.name
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.bottom: parent.bottom
                                height: 3
                                width: parent.width * modelData.energy
                                radius: 1.5
                                color: ui.theme.accentColor
                            }
                        }
                    }

                    // One row per track, a block per loop box
                    Repeater {
                        model: song.planOk ? song.tracks : []

                        Item {
                            id: row

                            readonly property var track: modelData

                            x: 0
                            y: blueprint.headerHeight + index * blueprint.rowHeight
                            width: blueprint.width
                            height: blueprint.rowHeight

                            Rectangle {
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                width: 4
                                height: parent.height - 6
                                radius: 2
                                color: root.partColors[row.track.part]
                            }

                            Column {
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                width: blueprint.nameWidth - 16

                                StyledTextLabel {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignLeft
                                    elide: Text.ElideRight
                                    font: ui.theme.bodyBoldFont
                                    text: row.track.name
                                }

                                StyledTextLabel {
                                    visible: blueprint.rowHeight >= 30
                                    width: parent.width
                                    horizontalAlignment: Text.AlignLeft
                                    elide: Text.ElideRight
                                    opacity: 0.7
                                    text: row.track.instrument
                                }
                            }

                            Repeater {
                                model: row.track.clips

                                Rectangle {
                                    x: blueprint.nameWidth + modelData.startBar * blueprint.barWidth
                                    y: 3
                                    width: Math.max(2, modelData.bars * blueprint.barWidth - 2)
                                    height: row.height - 6
                                    radius: 3
                                    color: root.partColors[row.track.part]
                                    opacity: modelData.fill ? 1.0 : 0.35 + 0.6 * modelData.energy
                                    border.width: modelData.fill ? 1 : 0
                                    border.color: ui.theme.fontPrimaryColor

                                    MouseArea {
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onEntered: blueprint.hoverText = row.track.fullName + "  ·  " + modelData.pattern
                                        onExited: blueprint.hoverText = ""
                                    }
                                }
                            }
                        }
                    }
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    elide: Text.ElideRight
                    opacity: 0.7
                    text: blueprint.hoverText !== "" ? blueprint.hoverText
                                                     : qsTrc("projectscene", "Point at a block to see its pattern. Brighter blocks play louder; outlined ones are drum fills.")
                }

                CheckBox {
                    Layout.fillWidth: true
                    visible: song.canReplaceLast
                    //: Random song panel; %1 is the title of the song made last
                    text: qsTrc("projectscene", "Replace “%1” (the last song made here)").arg(song.lastTitle)
                    checked: song.replaceLast
                    navigation.panel: navPanel
                    onClicked: song.replaceLast = !checked
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    visible: song.status !== ""
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    color: ui.theme.accentColor
                    text: song.status
                }
            }
        }

        SeparatorLine {}

        ButtonBox {
            Layout.fillWidth: true
            Layout.margins: 12

            navigationPanel.section: root.navigationSection
            navigationPanel.order: 100

            FlatButton {
                icon: IconCode.STAR
                orientation: Qt.Horizontal
                text: qsTrc("projectscene", "True random song")
                toolTipTitle: qsTrc("projectscene", "Make a song at once with everything left to chance")
                buttonRole: ButtonBoxModel.CustomRole
                buttonId: ButtonBoxModel.CustomButton + 1
                isLeftSide: true
                onClicked: song.trueRandom()
            }

            FlatButton {
                //: Random song panel: set every option at random (nothing is made yet)
                text: qsTrc("projectscene", "Shuffle options")
                toolTipTitle: qsTrc("projectscene", "Set every option at random, then look before you make it")
                buttonRole: ButtonBoxModel.CustomRole
                buttonId: ButtonBoxModel.CustomButton + 2
                isLeftSide: true
                onClicked: song.surprise()
            }

            FlatButton {
                text: qsTrc("global", "Close")
                buttonRole: ButtonBoxModel.RejectRole
                buttonId: ButtonBoxModel.Close
                onClicked: root.hide()
            }

            FlatButton {
                visible: song.canReplaceLast && song.replaceLast
                //: Random song panel: replace the last song with a new one, in one click
                text: qsTrc("projectscene", "Another one!")
                toolTipTitle: qsTrc("projectscene", "A new idea with the same options, replacing the last song")
                buttonRole: ButtonBoxModel.CustomRole
                buttonId: ButtonBoxModel.CustomButton + 3
                onClicked: {
                    song.reroll()
                    song.create()
                }
            }

            FlatButton {
                enabled: song.planOk
                accentButton: true
                text: song.canReplaceLast && song.replaceLast ? qsTrc("projectscene", "Replace song") : qsTrc("projectscene", "Create song")
                buttonRole: ButtonBoxModel.AcceptRole
                buttonId: ButtonBoxModel.Ok
                onClicked: song.create()
            }
        }
    }
}
