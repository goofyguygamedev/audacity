/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: one realtime effect in the docked Effects strip (ADR-0034). Tiles of one track sit
 * next to each other and together draw that track's box: a header in the track colour (with the
 * track name and an Add effect button on the box's first / last tile) and a border around them.
 * The effect's own controls are the same views its window shows (built-in views, or the
 * generic UI of plugins), so they change the effect live.
 */
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

import Audacity.Effects
import Audacity.BuiltinEffects
import Audacity.ProjectScene
import Audacity.UiComponents

Item {
    id: root

    required property int row
    required property string effectState
    required property int instanceId
    required property string effectName
    required property int trackId
    required property string trackName
    required property color trackColor
    required property bool isMaster
    required property bool isActive
    required property bool firstInTrack
    required property bool lastInTrack
    required property int indexInTrack
    required property int effectsInTrack
    required property bool dockable
    required property bool available

    property var dockModel: null
    property NavigationPanel navigationPanel: null

    readonly property int boxGap: 10
    readonly property int boxHeaderHeight: 26
    readonly property int cardMargin: 6
    readonly property int cardHeaderHeight: 30
    readonly property int presetsHeight: 30
    readonly property int minCardWidth: 280
    readonly property int maxCardWidth: 900

    readonly property color boxColor: isMaster ? ui.theme.fontPrimaryColor : trackColor

    function flash() {
        flashAnimation.restart()
    }

    implicitWidth: (firstInTrack ? boxGap : 0) + cardMargin * 2 + card.width
    width: implicitWidth

    // The track's box: header strip, border pieces, a light tint behind the cards.
    Item {
        id: box

        anchors.fill: parent
        anchors.leftMargin: root.firstInTrack ? root.boxGap : 0

        Rectangle {
            anchors.fill: parent
            color: root.boxColor
            opacity: 0.06
        }

        Rectangle {
            id: boxHeader

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: root.boxHeaderHeight
            color: Qt.rgba(root.boxColor.r, root.boxColor.g, root.boxColor.b, 0.35)

            StyledTextLabel {
                anchors.left: parent.left
                anchors.leftMargin: 8
                anchors.right: addButton.visible ? addButton.left : parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                visible: root.firstInTrack
                horizontalAlignment: Text.AlignLeft
                font: ui.theme.bodyBoldFont
                text: root.isMaster ? qsTrc("projectscene", "Master effects") : root.trackName
            }

            FlatButton {
                id: addButton

                anchors.right: parent.right
                anchors.rightMargin: 2
                anchors.verticalCenter: parent.verticalCenter
                width: 22
                height: 22
                visible: root.lastInTrack
                icon: IconCode.PLUS
                transparent: true
                toolTipTitle: root.isMaster ? qsTrc("projectscene", "Add master effect")
                                            : qsTrc("projectscene", "Add effect to “%1”").arg(root.trackName)

                navigation.panel: root.navigationPanel
                navigation.name: "AddEffect" + root.trackId
                navigation.order: root.row * 10 + 9

                AddEffectMenuModel {
                    id: addMenuModel
                    isMasterTrack: root.isMaster
                    targetTrackId: root.isMaster ? -1 : root.trackId
                }

                onClicked: {
                    addMenuModel.load()
                    addMenuLoader.toggleOpened(addMenuModel)
                }

                StyledMenuLoader {
                    id: addMenuLoader

                    onHandleMenuItem: function (itemId) {
                        addMenuModel.handleMenuItem(itemId)
                    }
                }
            }
        }

        // Border: top and bottom on every tile, left on the box's first, right on its last.
        Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: root.boxColor }
        Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: root.boxColor }
        Rectangle { visible: root.firstInTrack; anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: root.boxColor }
        Rectangle { visible: root.lastInTrack; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: root.boxColor }
    }

    Rectangle {
        id: card

        x: (root.firstInTrack ? root.boxGap : 0) + root.cardMargin
        y: root.boxHeaderHeight + root.cardMargin
        height: root.height - y - root.cardMargin
        width: Math.min(root.maxCardWidth, Math.max(root.minCardWidth, prv.viewerWidth + 2 * prv.viewPadding))

        radius: 4
        color: ui.theme.backgroundPrimaryColor
        border.width: 1
        border.color: ui.theme.strokeColor
        clip: true

        Rectangle {
            id: flashRect
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: 2
            border.color: ui.theme.accentColor
            opacity: 0

            SequentialAnimation {
                id: flashAnimation
                NumberAnimation { target: flashRect; property: "opacity"; to: 1; duration: 120 }
                PauseAnimation { duration: 500 }
                NumberAnimation { target: flashRect; property: "opacity"; to: 0; duration: 600 }
            }
        }

        QtObject {
            id: prv

            readonly property var viewer: viewerLoader.item
            readonly property real viewerWidth: viewer ? viewer.implicitWidth : 0
            readonly property int viewPadding: 8
            readonly property bool showsControls: root.dockable && root.available
        }

        // Header: bypass, name, move left/right, open in a window, remove.
        RowLayout {
            id: cardHeader

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 4
            height: root.cardHeaderHeight - 4
            spacing: 2

            BypassEffectButton {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                size: 24
                enabled: root.available
                isMasterEffect: root.isMaster
                accentButton: root.isActive
                navigation.panel: root.navigationPanel
                navigation.name: "Bypass" + root.row
                navigation.order: root.row * 10

                onClicked: root.dockModel.setActive(root.row, !root.isActive)
            }

            StyledTextLabel {
                Layout.fillWidth: true
                Layout.preferredWidth: 1 // elides: its one-line width must not widen the row
                Layout.leftMargin: 4
                horizontalAlignment: Text.AlignLeft
                font: ui.theme.bodyBoldFont
                text: root.effectName
                opacity: root.isActive ? 1 : 0.6
            }

            FlatButton {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                icon: IconCode.CHEVRON_LEFT
                transparent: true
                enabled: root.indexInTrack > 0
                toolTipTitle: qsTrc("projectscene", "Move earlier in the chain")
                navigation.panel: root.navigationPanel
                navigation.name: "MoveLeft" + root.row
                navigation.order: root.row * 10 + 1
                onClicked: root.dockModel.moveEffect(root.row, -1)
            }

            FlatButton {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                icon: IconCode.CHEVRON_RIGHT
                transparent: true
                enabled: root.indexInTrack < root.effectsInTrack - 1
                toolTipTitle: qsTrc("projectscene", "Move later in the chain")
                navigation.panel: root.navigationPanel
                navigation.name: "MoveRight" + root.row
                navigation.order: root.row * 10 + 2
                onClicked: root.dockModel.moveEffect(root.row, 1)
            }

            FlatButton {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                icon: IconCode.OPEN_LINK
                transparent: true
                enabled: root.available
                toolTipTitle: qsTrc("projectscene", "Open in its own window")
                navigation.panel: root.navigationPanel
                navigation.name: "OpenWindow" + root.row
                navigation.order: root.row * 10 + 3
                onClicked: root.dockModel.openInWindow(root.row)
            }

            FlatButton {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                icon: IconCode.DELETE_TANK
                transparent: true
                toolTipTitle: qsTrc("projectscene", "Remove effect")
                navigation.panel: root.navigationPanel
                navigation.name: "Remove" + root.row
                navigation.order: root.row * 10 + 4
                onClicked: root.dockModel.removeEffect(root.row)
            }
        }

        Loader {
            id: presetsLoader

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: cardHeader.bottom
            anchors.leftMargin: prv.viewPadding
            anchors.rightMargin: prv.viewPadding
            anchors.topMargin: 2
            height: active ? root.presetsHeight - 4 : 0

            active: prv.showsControls

            sourceComponent: EffectPresetsBar {
                instanceId: root.instanceId
                destructiveMode: false
                realtimeEffectState: root.effectState
                navigationPanel: root.navigationPanel
                navigationOrder: root.row * 10 + 5
            }
        }

        SeparatorLine {
            id: separator
            anchors.top: presetsLoader.bottom
            anchors.topMargin: 4
            visible: prv.showsControls
        }

        // The effect's controls; they scroll when the dock is shorter than they are.
        StyledFlickable {
            id: viewArea

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: separator.bottom
            anchors.bottom: parent.bottom
            anchors.margins: 1

            clip: true
            contentWidth: width
            contentHeight: viewerLoader.item ? viewerLoader.item.height + 2 * prv.viewPadding : 0
            interactive: contentHeight > height

            ScrollBar.vertical: StyledScrollBar {
                policy: viewArea.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            }

            Loader {
                id: viewerLoader

                x: prv.viewPadding
                y: prv.viewPadding

                active: prv.showsControls
                sourceComponent: {
                    switch (viewerModel.viewerComponentType) {
                    case ViewerComponentType.Builtin: return builtinViewer
                    case ViewerComponentType.Generated: return generatedViewer
                    }
                    return null
                }
            }
        }

        // Plugins with their own window, or effects that aren't available.
        Column {
            anchors.centerIn: viewArea
            width: viewArea.width - 24
            spacing: 10
            visible: !prv.showsControls

            StyledTextLabel {
                width: parent.width
                wrapMode: Text.WordWrap
                text: !root.available ? qsTrc("projectscene", "This effect isn't available on this computer.")
                                      : qsTrc("projectscene", "This plugin shows its controls in its own window.")
            }

            FlatButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: root.available
                text: qsTrc("projectscene", "Open window")
                navigation.panel: root.navigationPanel
                navigation.name: "OpenWindowBig" + root.row
                navigation.order: root.row * 10 + 6
                onClicked: root.dockModel.openInWindow(root.row)
            }
        }
    }

    // Registers the effect instance for its views while the tile lives (as an effect window does).
    RealtimeEffectViewerDialogModel {
        id: viewerModel
        effectState: prv.showsControls ? root.effectState : ""
        dialogView: null
        navigationPanel: root.navigationPanel
    }

    Component.onCompleted: {
        if (prv.showsControls) {
            viewerModel.load()
        }
    }

    Component {
        id: builtinViewer

        BuiltinEffectViewer {
            instanceId: root.instanceId
            dialogView: null
            usedDestructively: false
        }
    }

    Component {
        id: generatedViewer

        GeneratedEffectViewer {
            instanceId: root.instanceId
        }
    }
}
