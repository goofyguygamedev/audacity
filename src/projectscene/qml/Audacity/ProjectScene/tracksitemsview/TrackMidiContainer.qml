/*
* Audacity: A Digital Audio Editor
*
* daw/main: the timeline lane of a MIDI track: its notes drawn as blocks
*/
import QtQuick

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene

TrackItemsContainer {
    id: root

    property color trackColor: "transparent"

    contentComponent: Component {
        Item {
            clip: true

            MidiNotesView {
                id: notesView

                anchors.fill: parent
                // Same margins as the header keyboard (TrackItem.qml rightSideContainer), so rows line up
                anchors.topMargin: 6
                anchors.bottomMargin: 6

                trackId: root.trackId
                context: root.context
                noteColor: root.trackColor.a > 0 ? root.trackColor : ui.theme.accentColor

                onRegionContextMenuRequested: function (index, x, y) {
                    regionMenu.regionIndex = index
                    const mapped = notesView.mapToItem(regionMenu.parent, x, y)
                    regionMenu.show(Qt.point(mapped.x, mapped.y), [{
                            id: "deleteRegion",
                            //: Context menu item on a MIDI loop box (pattern) in a MIDI track
                            title: qsTrc("projectscene", "Delete pattern")
                        }])
                }
            }

            ContextMenuLoader {
                id: regionMenu

                property int regionIndex: -1

                onHandleMenuItem: function (itemId) {
                    if (itemId === "deleteRegion") {
                        notesView.deleteRegion(regionMenu.regionIndex)
                    }
                }
            }

            StyledTextLabel {
                anchors.left: parent.left
                anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                visible: notesView.noteCount === 0
                opacity: 0.5
                //: Shown in an empty MIDI track lane
                text: qsTrc("projectscene", "No notes yet: pick a pattern from “Add pattern…”, double-click to draw notes, or arm and record")
            }

            Component.onCompleted: notesView.init()
        }
    }
}
