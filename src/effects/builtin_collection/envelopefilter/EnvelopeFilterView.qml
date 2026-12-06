/*
 * Audacity: A Digital Audio Editor
 */
import QtQuick
import QtQuick.Layouts

import Muse.UiComponents

import Audacity.Effects
import Audacity.BuiltinEffects
import Audacity.BuiltinEffectsCollection

BuiltinEffectBase {
    id: root

    property string title: qsTrc("effects/envelopefilter", "Envelope Filter")
    property bool isApplyAllowed: true

    implicitWidth: panel.implicitWidth
    implicitHeight: panel.implicitHeight + (root.usedDestructively ? 16 : 0)

    builtinEffectModel: EnvelopeFilterViewModelFactory.createModel(root, root.instanceId)
    numNavigationPanels: 1

    property NavigationPanel controlsNavigationPanel: NavigationPanel {
        name: "EnvelopeFilterControls"
        enabled: root.enabled && root.visible
        direction: NavigationPanel.Horizontal
        section: root.dialogView ? root.dialogView.navigationSection : null
        order: 1
    }

    KnobsEffectPanel {
        id: panel

        width: parent.width
        model: root.builtinEffectModel
        navigationPanel: root.controlsNavigationPanel
        knobColumns: 4

        visual: Component {
            EnvelopeFilterGraph {
                model: root.builtinEffectModel
            }
        }
    }
}
