/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: the docked Effects strip at the bottom of the project page (ADR-0034). Every active
 * realtime effect of every track (and the master) as a tile with its own controls, grouped in one
 * box per track, scrolled from left to right.
 */
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene
import Audacity.UiComponents

Item {
    id: root

    property alias navigationSection: navPanel.section
    property alias navigationOrderStart: navPanel.order

    NavigationPanel {
        id: navPanel
        name: "EffectsDock"
        direction: NavigationPanel.Horizontal
        enabled: root.enabled && root.visible
        accessible.name: qsTrc("projectscene", "Effects dock")
    }

    EffectsDockModel {
        id: effectsDockModel

        onRevealRequested: function (row) {
            strip.positionViewAtIndex(row, ListView.Contain)
            prv.flashRow = row
            flashTimer.restart()
        }
    }

    Component.onCompleted: effectsDockModel.load()

    QtObject {
        id: prv
        property int flashRow: -1
    }

    // The delegate may only exist once the view has scrolled to it.
    Timer {
        id: flashTimer
        interval: 30
        onTriggered: {
            const tile = strip.itemAtIndex(prv.flashRow)
            if (tile) {
                tile.flash()
            }
        }
    }

    RowLayout {
        id: topBar

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        height: 30
        spacing: 12

        StyledTextLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1 // elides: its one-line width must not widen the row
            horizontalAlignment: Text.AlignLeft
            text: effectsDockModel.count === 0 ? qsTrc("projectscene", "No effects yet")
                                        //: %1 = number of effects
                                        : qsTrc("projectscene", "%1 effect(s)").arg(effectsDockModel.count)
        }

        CheckBox {
            id: dockSwitch

            Layout.preferredWidth: Math.min(implicitWidth, topBar.width * 0.6)
            Layout.rightMargin: 4 // its click area reaches 4 px past the box

            text: qsTrc("projectscene", "Open effects here instead of in windows")
            checked: effectsDockModel.dockEnabled

            navigation.panel: navPanel
            navigation.order: 0

            onClicked: effectsDockModel.dockEnabled = !checked
        }
    }

    ListView {
        id: strip

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: topBar.bottom
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 4

        orientation: ListView.Horizontal
        clip: true
        spacing: 0
        cacheBuffer: 600
        boundsBehavior: Flickable.StopAtBounds
        // Neither the wheel nor dragging moves the strip (the wheel belongs to the effect controls);
        // only the scroll bar below does.
        interactive: false
        rightMargin: 10

        model: effectsDockModel

        ScrollBar.horizontal: StyledScrollBar {
            id: stripScrollBar

            policy: strip.contentWidth > strip.width ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff

            // The wheel scrolls the strip only over its scroll bar.
            WheelHandler {
                target: null
                onWheel: function (event) {
                    const delta = event.angleDelta.x !== 0 ? event.angleDelta.x : event.angleDelta.y
                    const maxX = Math.max(0, strip.contentWidth + strip.rightMargin - strip.width)
                    strip.contentX = Math.max(strip.originX, Math.min(strip.originX + maxX, strip.contentX - delta))
                }
            }
        }

        delegate: EffectsDockTile {
            required property int index

            row: index
            height: strip.height - 10
            dockModel: effectsDockModel
            navigationPanel: navPanel
        }
    }

    Column {
        anchors.centerIn: strip
        width: Math.min(strip.width - 40, 520)
        spacing: 6
        visible: effectsDockModel.count === 0

        StyledTextLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            text: effectsDockModel.hasProject
                  ? qsTrc("projectscene", "Add an effect with a track's Effects button (or the master's) and its controls show up here, one box per track.")
                  : qsTrc("projectscene", "Open a project to see its effects here.")
        }
    }

    LayoutOverflowCheck {
        name: "Effects dock top bar"
        target: topBar
    }
}
