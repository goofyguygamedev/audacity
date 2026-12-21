/*
 * Audacity: A Digital Audio Editor
 *
 * daw/main: the effects dock setting (ADR-0034)
 */
import QtQuick

import Muse.Ui
import Muse.UiComponents

import Audacity.UiComponents 1.0
import Audacity.AppShell

BaseSection {
    id: root

    title: qsTrc("preferences", "Effects dock")
    spacing: 12

    property var pluginPreferencesModel: null

    CheckBox {
        width: parent.width

        text: qsTrc("preferences", "Open effects in the dock at the bottom instead of in windows")
        checked: root.pluginPreferencesModel ? root.pluginPreferencesModel.effectsDockEnabled : true

        navigation.name: "EffectsDockEnabled"
        navigation.panel: root.navigation
        navigation.row: 0

        onClicked: {
            root.pluginPreferencesModel.effectsDockEnabled = !checked
        }
    }

    StyledTextLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignLeft
        text: qsTrc("preferences", "Every track's effects are shown side by side, one box per track, and can be changed live. Plugins with their own window still open it. Show or hide the dock with View › Effects dock.")
    }
}
