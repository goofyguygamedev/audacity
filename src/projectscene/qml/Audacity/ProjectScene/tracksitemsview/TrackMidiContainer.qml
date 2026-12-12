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
                    // The box's pattern name(s) first, as information, then the actions
                    const names = notesView.regionNames(index)
                    let items = []
                    for (let i = 0; i < names.length; ++i) {
                        items.push({
                            id: "patternName" + i,
                            //: Right-click menu of a MIDI loop box: the pattern it holds, e.g. "Pattern: Funk & Soul › Drums › 03 Tight groove"
                            title: (names.length > 1 && i > 0 ? qsTrc("projectscene", "Also here: %1") : qsTrc("projectscene", "Pattern: %1")).arg(names[i]),
                            enabled: false
                        })
                    }
                    if (items.length > 0) {
                        items.push({})
                    }
                    items.push({
                        id: "quantize",
                        //: Context menu of a MIDI loop box (pattern): a submenu of grids to move its notes onto
                        title: qsTrc("projectscene", "Quantize"),
                        subitems: notesView.quantizeMenuItems()
                    })
                    // daw/main: effect curves (ADR-0015)
                    effectCurveMenuModel.load()
                    items.push({
                        id: "addEffectCurve",
                        //: Context menu of a MIDI loop box (pattern): a submenu of effects to add as a curve over the box
                        title: qsTrc("projectscene", "Add effect curve"),
                        subitems: effectCurveMenuModel.items
                    })
                    items.push({})
                    items.push({
                        id: "deleteRegion",
                        //: Context menu item on a MIDI loop box (pattern) in a MIDI track
                        title: qsTrc("projectscene", "Delete pattern")
                    })
                    regionMenu.show(Qt.point(mapped.x, mapped.y), items)
                }
            }

            // daw/main: effect curves over the boxes (ADR-0015); only takes the mouse near a curve
            EffectCurvesLayer {
                id: effectCurvesLayer

                anchors.fill: notesView
                trackId: root.trackId
                clipId: -1
                originTime: root.context ? root.context.frameStartTime : 0
                zoom: root.context ? root.context.zoom : 1
                // Below the boxes' top bars, which move them
                drawingTop: 9
            }

            EffectCurveMenuModel {
                id: effectCurveMenuModel
            }

            ContextMenuLoader {
                id: regionMenu

                property int regionIndex: -1

                onHandleMenuItem: function (itemId) {
                    if (itemId === "deleteRegion") {
                        notesView.deleteRegion(regionMenu.regionIndex)
                        return
                    }
                    if (notesView.quantizeRegion(regionMenu.regionIndex, itemId)) {
                        return
                    }
                    const effectId = effectCurveMenuModel.effectIdOf(itemId)
                    if (effectId !== "") {
                        effectCurvesLayer.addCurve(regionMenu.regionIndex, effectId)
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
