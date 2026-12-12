/*
* Audacity: A Digital Audio Editor
*
* daw/main: the effect curves of an audio clip or of a MIDI track's boxes, with their right-click menu
*/
import QtQuick

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene

Item {
    id: root

    property alias trackId: curvesView.trackId
    //! The audio clip, or -1 for the MIDI boxes of the track
    property alias clipId: curvesView.clipId
    //! The timeline time at x = 0, and pixels per second
    property alias originTime: curvesView.originTime
    property alias zoom: curvesView.zoom
    property alias drawingTop: curvesView.drawingTop
    readonly property int curveCount: curvesView.curveCount

    function addCurve(regionIndex, effectId) {
        curvesView.addCurve(regionIndex, effectId)
    }

    EffectCurvesView {
        id: curvesView

        anchors.fill: parent

        onCurveContextMenuRequested: function (index, x, y) {
            curveMenu.curveIndex = index
            const info = curvesView.curveInfo(index)
            let items = []
            if (info.hasEffect) {
                items.push({
                    id: "settings",
                    //: Right-click menu of an effect curve; %1 is the effect's name, e.g. "Edit “Reverb” settings…"
                    title: qsTrc("projectscene", "Edit “%1” settings…").arg(info.name)
                })
            }
            items.push({
                id: "reset",
                //: Right-click menu of an effect curve: back to the starting shape
                title: qsTrc("projectscene", "Reset curve")
            })
            items.push({})
            items.push({
                id: "remove",
                title: info.hasEffect
                       //: Right-click menu of an effect curve; %1 is the effect's name
                       ? qsTrc("projectscene", "Remove “%1” curve").arg(info.name)
                       //: Right-click menu of an effect curve whose effect is gone
                       : qsTrc("projectscene", "Remove curve")
            })
            curveMenu.show(Qt.point(x, y), items)
        }
    }

    ContextMenuLoader {
        id: curveMenu

        property int curveIndex: -1

        onHandleMenuItem: function (itemId) {
            if (itemId === "settings") {
                curvesView.showSettings(curveMenu.curveIndex)
            } else if (itemId === "reset") {
                curvesView.resetCurve(curveMenu.curveIndex)
            } else if (itemId === "remove") {
                curvesView.removeCurve(curveMenu.curveIndex)
            }
        }
    }
}
