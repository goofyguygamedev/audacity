/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: "Sound packs" (MIDI track instrument and SoundFont pickers > "Get more sounds…",
 * View > Sound packs…): optional SoundFonts. Nothing is downloaded unless the user picks it (ADR-0022).
 */
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene

StyledDialogView {
    id: root

    title: qsTrc("projectscene", "Sound packs")

    contentWidth: 920
    contentHeight: 620

    modal: false
    resizable: true

    SoundPacksModel {
        id: packs
    }

    Component.onCompleted: packs.load()

    NavigationPanel {
        id: navPanel
        name: "SoundPacksList"
        section: root.navigationSection
        order: 1
        direction: NavigationPanel.Vertical
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            Layout.bottomMargin: 8
            spacing: 4

            StyledTextLabel {
                Layout.fillWidth: true
                Layout.preferredWidth: 1 // wrapped text: its one-line width must not widen the layout
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                text: qsTrc("projectscene", "Extra sounds for MIDI tracks. They are all optional and free to use: nothing is downloaded unless you choose it, and you can remove any of them here.")
            }

            StyledTextLabel {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere // long folder paths
                opacity: 0.7
                //: %1 is a folder on the user's computer
                text: qsTrc("projectscene", "Downloads go to %1").arg(packs.installDir) + " · " + packs.installedSummary
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            color: ui.theme.textFieldColor
            border.color: ui.theme.strokeColor
            border.width: 1
            radius: 3

            StyledListView {
                id: list

                anchors.fill: parent
                anchors.margins: 1
                clip: true
                model: packs
                spacing: 0

                delegate: Column {
                    id: row

                    width: list.width

                    readonly property bool firstOfCategory: index === 0 || packs.categoryAt(index - 1) !== model.category
                    readonly property bool busy: model.status === 1
                    readonly property bool present: model.status === 2 || model.status === 3

                    StyledTextLabel {
                        visible: row.firstOfCategory
                        width: parent.width
                        leftPadding: 12
                        topPadding: index === 0 ? 8 : 16
                        bottomPadding: 2
                        horizontalAlignment: Text.AlignLeft
                        font: ui.theme.bodyBoldFont
                        opacity: 0.8
                        text: model.category
                    }

                    Item {
                        width: parent.width
                        height: content.implicitHeight + 16

                        RowLayout {
                            id: content

                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 8
                            anchors.leftMargin: 12
                            spacing: 12

                            ColumnLayout {
                                id: info

                                Layout.fillWidth: true
                                Layout.preferredWidth: 1 // takes what the button leaves, never more
                                spacing: 3

                                // name, size, state: wraps onto a second line when narrow
                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    StyledTextLabel {
                                        width: Math.min(implicitWidth, info.width)
                                        horizontalAlignment: Text.AlignLeft
                                        wrapMode: Text.WordWrap
                                        font: ui.theme.bodyBoldFont
                                        text: model.name
                                    }

                                    StyledTextLabel {
                                        horizontalAlignment: Text.AlignLeft
                                        opacity: 0.6
                                        text: model.sizeText
                                    }

                                    StyledTextLabel {
                                        visible: row.present
                                        horizontalAlignment: Text.AlignLeft
                                        color: ui.theme.accentColor
                                        text: model.status === 3 ? qsTrc("projectscene", "Built in") : qsTrc("projectscene", "Installed")
                                    }
                                }

                                StyledTextLabel {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    horizontalAlignment: Text.AlignLeft
                                    wrapMode: Text.WordWrap
                                    text: model.description
                                }

                                StyledTextLabel {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    visible: model.highlights.length > 0
                                    horizontalAlignment: Text.AlignLeft
                                    wrapMode: Text.WordWrap
                                    opacity: 0.7
                                    text: model.highlights.join(" · ")
                                }

                                // author and licence, then the links: the links move to the next line when narrow
                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 12

                                    StyledTextLabel {
                                        width: Math.min(implicitWidth, info.width)
                                        height: Math.max(implicitHeight, 28)
                                        horizontalAlignment: Text.AlignLeft
                                        wrapMode: Text.WordWrap
                                        opacity: 0.7
                                        //: Sound packs window; %1 is who made it, %2 the licence
                                        text: model.author !== "" ? qsTrc("projectscene", "By %1 · %2").arg(model.author).arg(model.license)
                                                                  : model.license
                                    }

                                    FlatButton {
                                        visible: model.licenseUrl !== ""
                                        buttonType: FlatButton.TextOnly
                                        transparent: true
                                        text: qsTrc("projectscene", "Licence")
                                        onClicked: packs.openLink(model.licenseUrl)
                                    }

                                    FlatButton {
                                        visible: model.homepage !== ""
                                        buttonType: FlatButton.TextOnly
                                        transparent: true
                                        text: qsTrc("projectscene", "Home page")
                                        onClicked: packs.openLink(model.homepage)
                                    }
                                }

                                ProgressBar {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 20
                                    visible: row.busy
                                    value: model.progress
                                    progressStatus: model.progressText
                                }

                                StyledTextLabel {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    visible: model.status === 4 && model.error !== ""
                                    horizontalAlignment: Text.AlignLeft
                                    wrapMode: Text.WordWrap
                                    color: "#e5484d"
                                    text: model.error
                                }
                            }

                            FlatButton {
                                Layout.alignment: Qt.AlignTop
                                Layout.preferredWidth: 110
                                visible: model.status !== 3
                                accentButton: model.status === 0 || model.status === 4
                                text: row.busy ? qsTrc("global", "Cancel")
                                               : model.status === 2 ? qsTrc("projectscene", "Remove…")
                                                                    : model.status === 4 ? qsTrc("projectscene", "Try again")
                                                                                         : qsTrc("projectscene", "Download")
                                navigation.panel: navPanel
                                navigation.order: index
                                onClicked: {
                                    if (row.busy) {
                                        packs.cancel(index)
                                    } else if (model.status === 2) {
                                        packs.remove(index)
                                    } else {
                                        packs.download(index)
                                    }
                                }
                            }
                        }

                        SeparatorLine {
                            anchors.bottom: parent.bottom
                            opacity: 0.5
                        }
                    }
                }
            }
        }

        ButtonBox {
            Layout.fillWidth: true
            Layout.margins: 12

            navigationPanel.section: root.navigationSection
            navigationPanel.order: 100

            FlatButton {
                text: qsTrc("projectscene", "Open folder")
                buttonRole: ButtonBoxModel.CustomRole
                buttonId: ButtonBoxModel.CustomButton + 1
                isLeftSide: true
                onClicked: packs.openFolder()
            }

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
