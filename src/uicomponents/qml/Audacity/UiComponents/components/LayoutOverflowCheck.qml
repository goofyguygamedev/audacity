/*
* Audacity: A Digital Audio Editor
*
* daw/main: a guard against clipped UI (rules in docs/daw-qml-layout-rules.md). Put one in a window
* or panel and point `target` at the item whose edges must not be crossed (the scroll area's
* content, a footer, the window's root). Whenever sizes settle, every visible child that sticks out
* past the target's right edge (and bottom edge, with checkHeight) is logged as
*     LAYOUT-OVERFLOW <name>: "<child>" right 812 > 760 ...
* so a cut-off button shows up in the log and in testflow runs, not only on screen.
*/
import QtQuick

Item {
    id: root

    //! The item whose edges must hold everything inside it
    property Item target: null
    //! Names the window in the log
    property string name: ""
    //! Also check the bottom edge (not for the content of a scroll area, which may be taller)
    property bool checkHeight: false
    //! How many pixels a child may stick out (anti-aliasing, borders)
    property real tolerance: 1

    //! The last check's findings (empty = everything fits); for tests
    property var problems: []

    visible: false
    width: 0
    height: 0

    function describe(item) {
        var what = item.text !== undefined && String(item.text) !== "" ? "\"" + String(item.text).substring(0, 40) + "\""
                 : (item.objectName ? item.objectName : String(item).replace(/\(.*$/, ""))
        return what
    }

    function check() {
        if (!target || !target.visible || target.width <= 0) {
            return
        }
        var found = []
        var stack = [target]
        while (stack.length > 0 && found.length < 40) {
            var item = stack.pop()
            var kids = item.children
            for (var i = 0; i < kids.length; ++i) {
                var c = kids[i]
                if (!c || !c.visible || c.width <= 0 || c.height <= 0 || c === root) {
                    continue
                }
                var p = c.mapToItem(target, 0, 0)
                var right = p.x + c.width
                var bottom = p.y + c.height
                if (right > target.width + tolerance) {
                    // the minimum width says which child forces the width (a layout can't go below it)
                    var minW = c.Layout && c.Layout.minimumWidth > 0 ? ", min " + Math.round(c.Layout.minimumWidth) : ""
                    found.push(describe(c) + " right " + Math.round(right) + " > " + Math.round(target.width)
                               + " (implicit " + Math.round(c.implicitWidth) + minW + ")")
                } else if (checkHeight && bottom > target.height + tolerance) {
                    found.push(describe(c) + " bottom " + Math.round(bottom) + " > " + Math.round(target.height))
                } else if (!c.clip) {
                    stack.push(c) // its own children may still stick out; a clipping item hides them
                }
            }
        }
        problems = found
        if (found.length > 0) {
            console.warn("LAYOUT-OVERFLOW " + name + ": " + found.join("; "))
        }
    }

    // Sizes settle in several passes (wrapped text, layouts, late bindings): check once they rest
    Timer {
        id: settle
        interval: 400
        onTriggered: root.check()
    }

    Connections {
        target: root.target
        function onWidthChanged() { settle.restart() }
        function onHeightChanged() { settle.restart() }
        function onImplicitWidthChanged() { settle.restart() }
        function onImplicitHeightChanged() { settle.restart() }
        function onVisibleChanged() { settle.restart() }
    }

    Component.onCompleted: settle.restart()
}
