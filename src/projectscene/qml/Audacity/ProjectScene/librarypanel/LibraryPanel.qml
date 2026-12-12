/*
* Audacity: A Digital Audio Editor
*
* daw/main: the Library panel: search, filter, preview and add patterns (ADR-0021)
*/
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene

Item {
    id: root

    property alias navigationSection: navPanel.section
    property alias navigationOrderStart: navPanel.order

    NavigationPanel {
        id: navPanel
        name: "LibraryPanel"
        direction: NavigationPanel.Vertical
        enabled: root.enabled && root.visible
    }

    LibraryPanelModel {
        id: libraryModel

        onSearchCleared: {
            searchDelay.stop()
            searchField.clear()
        }
    }

    onVisibleChanged: {
        if (visible) {
            libraryModel.reload()
        } else {
            libraryModel.stopPreview()
        }
    }

    ColumnLayout {
        id: filters

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 8

        spacing: 6

        SearchField {
            id: searchField

            Layout.fillWidth: true

            //: Placeholder of the Library panel's search box
            hint: qsTrc("projectscene", "Search patterns: “mellow pad”, “dnb”…")

            navigation.panel: navPanel
            navigation.order: 0

            onSearchTextChanged: searchDelay.restart()

            Timer {
                id: searchDelay
                interval: 120
                onTriggered: libraryModel.searchText = searchField.searchText
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            StyledDropdown {
                id: genreDropdown

                Layout.fillWidth: true
                Layout.preferredWidth: 1

                //: First entry of the genre filter in the Library panel
                model: [{ "value": "", "title": qsTrc("projectscene", "All genres") }].concat(libraryModel.genres)
                textRole: "title"
                valueRole: "value"
                currentIndex: Math.max(0, indexOfValue(libraryModel.genre))
                popupItemsCount: 20

                navigation.panel: navPanel
                navigation.order: 1

                onActivated: function(index, value) {
                    libraryModel.genre = value
                }
            }

            StyledDropdown {
                id: kindDropdown

                Layout.fillWidth: true
                Layout.preferredWidth: 1

                //: First entry of the pattern kind filter in the Library panel
                model: [{ "value": "", "title": qsTrc("projectscene", "All kinds") }].concat(libraryModel.kinds)
                textRole: "title"
                valueRole: "value"
                currentIndex: Math.max(0, indexOfValue(libraryModel.kind))

                navigation.panel: navPanel
                navigation.order: 2

                onActivated: function(index, value) {
                    libraryModel.kind = value
                }
            }
        }

        // Descriptor pairs: picking one side drops the other
        GridLayout {
            Layout.fillWidth: true

            columns: 2
            columnSpacing: 4
            rowSpacing: 4

            Repeater {
                model: libraryModel.tagPairs

                delegate: RowLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    readonly property var pair: modelData
                    readonly property int pairIndex: index

                    Repeater {
                        model: [ { "tag": pair.first, "title": pair.firstTitle }, { "tag": pair.second, "title": pair.secondTitle } ]

                        delegate: FlatButton {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1

                            readonly property bool on: libraryModel.tags.indexOf(modelData.tag) >= 0

                            text: modelData.title
                            textFont: ui.theme.bodyFont
                            minWidth: 40
                            margins: 4
                            accentButton: on

                            navigation.panel: navPanel
                            navigation.order: 10 + pairIndex * 2 + index

                            onClicked: libraryModel.toggleTag(modelData.tag)
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Repeater {
                //: Library panel collections: everything, starred patterns, patterns added lately
                model: [ qsTrc("projectscene", "All"), qsTrc("projectscene", "Favourites"), qsTrc("projectscene", "Recent") ]

                delegate: FlatButton {
                    Layout.fillWidth: true

                    text: modelData
                    minWidth: 40
                    margins: 6
                    accentButton: libraryModel.collection === index

                    navigation.panel: navPanel
                    navigation.order: 30 + index

                    onClicked: libraryModel.collection = index
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            CheckBox {
                Layout.fillWidth: true

                //: Library panel filter: only patterns in the project's time signature (e.g. 3/4)
                text: qsTrc("projectscene", "Fits the project's time")
                checked: libraryModel.fitsProject

                navigation.panel: navPanel
                navigation.order: 40

                onClicked: libraryModel.fitsProject = !checked
            }

            FlatButton {
                visible: libraryModel.hasFilters

                //: Library panel: reset the search and every filter
                text: qsTrc("projectscene", "Clear")
                minWidth: 40

                navigation.panel: navPanel
                navigation.order: 41

                onClicked: {
                    searchField.clear()
                    libraryModel.clearFilters()
                }
            }
        }

        StyledTextLabel {
            Layout.fillWidth: true

            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            opacity: 0.8

            text: {
                //: Library panel status: %1 patterns shown out of %2
                let count = qsTrc("projectscene", "%1 of %2").arg(libraryModel.resultCount).arg(libraryModel.totalCount)
                if (!libraryModel.projectOpen) {
                    return count
                }
                if (libraryModel.targetTrackName === "") {
                    //: Library panel status: no MIDI track is highlighted, so adding makes one
                    return count + " · " + qsTrc("projectscene", "Adds to a new MIDI track")
                }
                //: Library panel status: where double-click or + adds a pattern; %1 is a track name
                return count + " · " + qsTrc("projectscene", "Adds to “%1”").arg(libraryModel.targetTrackName)
            }
        }
    }

    StyledListView {
        id: listView

        anchors.top: filters.bottom
        anchors.topMargin: 6
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        model: libraryModel
        scrollBarPolicy: ScrollBar.AsNeeded
        clip: true

        StyledTextLabel {
            anchors.centerIn: parent
            width: parent.width - 32

            visible: listView.count === 0
            wrapMode: Text.WordWrap
            opacity: 0.7

            text: libraryModel.collection === 1
                  //: Library panel, empty favourites
                  ? qsTrc("projectscene", "No favourites yet. Click the star on a pattern to keep it here.")
                  : libraryModel.collection === 2
                    //: Library panel, nothing added yet
                    ? qsTrc("projectscene", "Patterns you add show up here.")
                    //: Library panel, the search found nothing
                    : qsTrc("projectscene", "No patterns match. Try fewer words or clear the filters.")
        }

        delegate: ListItemBlank {
            id: row

            width: ListView.view.width
            height: 52

            navigation.panel: navPanel
            navigation.order: 100 + model.index
            navigation.accessible.name: model.name + ", " + model.genre + ", " + model.details

            onDoubleClicked: libraryModel.addToTrack(model.index)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 4
                anchors.rightMargin: 8
                spacing: 4

                FlatButton {
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28

                    transparent: !model.previewing
                    accentButton: model.previewing
                    icon: model.previewing ? IconCode.STOP_FILL : IconCode.PLAY_FILL

                    //: Tooltip of the play button on a pattern in the Library panel
                    toolTipTitle: model.previewing ? qsTrc("projectscene", "Stop") : qsTrc("projectscene", "Preview")

                    onClicked: libraryModel.togglePreview(model.index)
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    StyledTextLabel {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignLeft
                        elide: Text.ElideRight
                        font: ui.theme.bodyBoldFont
                        text: model.name
                    }

                    StyledTextLabel {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignLeft
                        elide: Text.ElideRight
                        opacity: 0.8
                        text: model.genre + " · " + model.details
                    }

                    StyledTextLabel {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignLeft
                        elide: Text.ElideRight
                        opacity: 0.6
                        visible: model.tags.length > 0
                        text: model.tags.join(" · ")
                    }
                }

                FlatButton {
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28

                    transparent: true
                    icon: IconCode.STAR
                    iconColor: model.favourite ? ui.theme.accentColor : ui.theme.fontPrimaryColor
                    opacity: model.favourite || row.mouseArea.containsMouse || mouseArea.containsMouse ? 1 : 0.35

                    //: Tooltip of the star on a pattern in the Library panel
                    toolTipTitle: model.favourite ? qsTrc("projectscene", "Remove from favourites") : qsTrc("projectscene", "Add to favourites")

                    onClicked: libraryModel.toggleFavourite(model.index)
                }

                FlatButton {
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28

                    transparent: true
                    icon: IconCode.PLUS

                    //: Tooltip of the + button on a pattern in the Library panel (double-click does the same)
                    toolTipTitle: qsTrc("projectscene", "Add at the play position")

                    onClicked: libraryModel.addToTrack(model.index)
                }
            }
        }
    }
}
