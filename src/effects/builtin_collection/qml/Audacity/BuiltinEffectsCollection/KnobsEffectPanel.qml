/*
 * Audacity: A Digital Audio Editor
 */
// daw/main: the UI for effects built on KnobEffectViewModel: an optional dropdown and checkbox,
// then one knob per parameter.
import QtQuick
import QtQuick.Layouts

import Muse.UiComponents

import Audacity.BuiltinEffectsCollection

ColumnLayout {
    id: root

    required property var model           // a KnobEffectViewModel
    property NavigationPanel navigationPanel: null
    property int knobRadius: 24
    property int knobColumns: 99           // knobs per row
    property Component visual: null        // optional graph/meter shown above the knobs

    spacing: 16

    RowLayout {
        visible: root.model.choiceTitle !== ""
        spacing: 12

        StyledTextLabel {
            text: root.model.choiceTitle
        }

        StyledDropdown {
            Layout.preferredWidth: 260
            height: 28

            navigation.panel: root.navigationPanel
            navigation.order: 0
            navigation.accessible.name: root.model.choiceTitle

            model: root.model.choices
            currentIndex: root.model.choice

            onActivated: function (index, value) {
                root.model.setChoice(index)
                root.model.commitSettings()
            }
        }
    }

    Loader {
        Layout.fillWidth: true
        active: root.visual !== null
        visible: active
        sourceComponent: root.visual
    }

    RoundedRectangle {
        Layout.fillWidth: true
        Layout.preferredWidth: knobs.implicitWidth + 2 * 32
        Layout.preferredHeight: knobs.implicitHeight + 2 * 24

        color: ui.theme.backgroundSecondaryColor
        border.color: ui.theme.strokeColor
        border.width: 1
        radius: 4

        GridLayout {
            id: knobs

            anchors.centerIn: parent
            columns: root.knobColumns
            columnSpacing: 40
            rowSpacing: 16

            Repeater {
                // A count, not the list: the knobs stay put (and keep the mouse) while values change.
                model: root.model.params.length

                BigParameterKnob {
                    required property int index

                    parameter: root.model.params[index]
                    middle: parameter["middle"] !== undefined ? parameter["middle"] : null
                    radius: root.knobRadius

                    navigation.panel: root.navigationPanel
                    navigation.order: 2 + index

                    onNewValueRequested: function (key, newValue) {
                        root.model.setParam(key, newValue)
                    }

                    onCommitRequested: root.model.commitSettings()
                }
            }
        }
    }

    CheckBox {
        visible: root.model.toggleTitle !== ""

        navigation.panel: root.navigationPanel
        navigation.order: 1

        text: root.model.toggleTitle
        checked: root.model.toggle
        onClicked: {
            root.model.setToggle(!root.model.toggle)
            root.model.commitSettings()
        }
    }
}
