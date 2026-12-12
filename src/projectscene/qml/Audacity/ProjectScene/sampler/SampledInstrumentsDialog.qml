/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: "Sampled instruments" (MIDI track instrument picker > "Manage sampled instruments…"):
 * the instruments made from audio, grouped by category. Rename one, move it to another category,
 * edit its sound again in the sampler, or delete it.
 */
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene

StyledDialogView {
    id: root

    //! Select this instrument when the dialog opens (its .sf2 path)
    property string path: ""

    title: qsTrc("projectscene", "Sampled instruments")

    contentWidth: 720
    contentHeight: 460

    modal: true
    resizable: false

    SampledInstrumentsModel {
        id: library

        onItemsChanged: prv.reselect()
    }

    QtObject {
        id: prv

        property int current: -1
        property string currentPath: ""
        readonly property var item: current >= 0 && current < library.items.length ? library.items[current] : null

        // Edits in the details pane, before "Rename / move"
        property string editName: ""
        property int editCategory: 0
        property string editNewFolder: ""
        readonly property bool changed: item !== null
                                        && (editName !== item.name || editCategory !== library.categoryIndexOf(current)
                                            || library.isNewCategory(editCategory))

        function select(index) {
            current = index
            currentPath = index >= 0 && index < library.items.length ? library.items[index].path : ""
            if (item) {
                editName = item.name
                editCategory = library.categoryIndexOf(index)
                editNewFolder = ""
            }
        }

        // The list changed (saved, renamed, deleted): keep the same instrument selected if it's still there
        function reselect() {
            let index = currentPath !== "" ? library.indexOfPath(currentPath) : -1
            if (index < 0 && library.items.length > 0) {
                index = Math.min(Math.max(0, current), library.items.length - 1)
            }
            select(index)
        }
    }

    Component.onCompleted: {
        library.load()
        prv.currentPath = root.path
        prv.reselect()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 16
            spacing: 16

            // ---- the list
            Rectangle {
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                color: ui.theme.textFieldColor
                border.color: ui.theme.strokeColor
                border.width: 1
                radius: 3

                StyledListView {
                    id: list

                    anchors.fill: parent
                    anchors.margins: 1
                    clip: true
                    model: library.items
                    currentIndex: prv.current

                    delegate: Column {
                        width: list.width

                        readonly property bool firstOfCategory: index === 0 || library.items[index - 1].category !== modelData.category

                        StyledTextLabel {
                            visible: firstOfCategory
                            width: parent.width
                            leftPadding: 10
                            topPadding: index === 0 ? 6 : 12
                            bottomPadding: 4
                            horizontalAlignment: Text.AlignLeft
                            font: ui.theme.bodyBoldFont
                            opacity: 0.8
                            text: modelData.categoryLabel
                        }

                        ListItemBlank {
                            width: parent.width
                            height: 30
                            isSelected: index === prv.current
                            onClicked: prv.select(index)

                            StyledTextLabel {
                                anchors.left: parent.left
                                anchors.leftMargin: 20
                                anchors.right: usedLabel.left
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                horizontalAlignment: Text.AlignLeft
                                text: modelData.name
                            }

                            StyledTextLabel {
                                id: usedLabel

                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                visible: modelData.usedHere > 0
                                opacity: 0.6
                                //: Sampled instruments list: the instrument is used by tracks of the open project
                                text: qsTrc("projectscene", "in use")
                            }
                        }
                    }
                }

                StyledTextLabel {
                    anchors.fill: parent
                    anchors.margins: 16
                    visible: library.items.length === 0
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    text: qsTrc("projectscene", "No sampled instruments yet. Make one from an audio track's or clip's ⋯ menu: “Make MIDI instrument from audio…”.")
                }
            }

            // ---- the selected instrument
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10
                enabled: prv.item !== null

                StyledTextLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    font: ui.theme.headerBoldFont
                    elide: Text.ElideRight
                    text: prv.item ? prv.item.name : ""
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    text: !prv.item ? ""
                                    : prv.item.usedHere > 0
                                      //: Sampled instruments dialog: how many tracks of the open project play this instrument
                                      ? qsTrc("projectscene", "Used by %n track(s) in this project.", "", prv.item.usedHere)
                                      : qsTrc("projectscene", "Not used in this project.")
                }

                SeparatorLine {
                    Layout.fillWidth: true
                }

                // Rename / move
                StyledTextLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    font: ui.theme.bodyBoldFont
                    text: qsTrc("projectscene", "Name and category")
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 12
                    rowSpacing: 8

                    StyledTextLabel {
                        Layout.preferredWidth: 80
                        horizontalAlignment: Text.AlignLeft
                        text: qsTrc("projectscene", "Name")
                    }
                    TextInputField {
                        Layout.fillWidth: true
                        currentText: prv.editName
                        onTextChanged: function (newTextValue) {
                            prv.editName = newTextValue
                        }
                    }

                    StyledTextLabel {
                        Layout.preferredWidth: 80
                        horizontalAlignment: Text.AlignLeft
                        text: qsTrc("projectscene", "Category")
                    }
                    StyledDropdown {
                        Layout.fillWidth: true
                        model: library.categories
                        currentIndex: prv.editCategory
                        onActivated: function (index, value) {
                            prv.editCategory = index
                        }
                    }

                    StyledTextLabel {
                        Layout.preferredWidth: 80
                        visible: library.isNewCategory(prv.editCategory)
                        horizontalAlignment: Text.AlignLeft
                        text: qsTrc("projectscene", "Folder name")
                    }
                    TextInputField {
                        Layout.fillWidth: true
                        visible: library.isNewCategory(prv.editCategory)
                        currentText: prv.editNewFolder
                        hint: qsTrc("projectscene", "e.g. Vocal chops")
                        onTextChanged: function (newTextValue) {
                            prv.editNewFolder = newTextValue
                        }
                    }
                }

                FlatButton {
                    text: qsTrc("projectscene", "Rename / move")
                    enabled: prv.changed
                    onClicked: {
                        const newPath = library.apply(prv.current, prv.editName, prv.editCategory, prv.editNewFolder)
                        if (newPath !== "") {
                            prv.currentPath = newPath
                            prv.reselect()
                        }
                    }
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    opacity: 0.6
                    text: qsTrc("projectscene", "Projects that use it keep finding it after a rename or move.")
                }

                SeparatorLine {
                    Layout.fillWidth: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    FlatButton {
                        text: qsTrc("projectscene", "Edit sound…")
                        accentButton: true
                        enabled: prv.item !== null && prv.item.editable
                        toolTipTitle: prv.item && !prv.item.editable
                                      ? qsTrc("projectscene", "Made before instruments kept their audio, so it can't be re-made. Make it again from the audio to edit it.")
                                      : ""
                        onClicked: library.edit(prv.current)
                    }

                    FlatButton {
                        text: qsTrc("projectscene", "Show in folder")
                        onClicked: library.showInFolder(prv.current)
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    FlatButton {
                        text: qsTrc("projectscene", "Delete…")
                        onClicked: library.remove(prv.current)
                    }
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    visible: prv.item !== null && !prv.item.editable
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    opacity: 0.6
                    text: qsTrc("projectscene", "This instrument was made before the audio was kept with it, so its sound can't be edited.")
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    visible: library.errorText !== ""
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    color: "#e5484d"
                    text: library.errorText
                }

                Item {
                    Layout.fillHeight: true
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
                text: qsTrc("global", "Close")
                buttonRole: ButtonBoxModel.RejectRole
                buttonId: ButtonBoxModel.Close
                isNarrow: true
                onClicked: root.hide()
            }
        }
    }
}
