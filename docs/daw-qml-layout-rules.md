# QML layout rules for windows, popups and panels (daw/main)

The fork's windows kept losing controls off their right or bottom edge (the Sound packs window,
the Convert to MIDI dialog, the Voice settings window's Close button). Each time the cause was one of
the few mistakes below. Follow these rules for every new or changed window, popup, panel or header.

## The rules

1. **Wrapped text never sets the width.** A `Text`/`StyledTextLabel` with `wrapMode` reports its
   whole text on one line as its implicit width, which widens its row and pushes everything after
   it out of view. Give every wrapped label in a layout both:
   ```qml
   Layout.fillWidth: true
   Layout.preferredWidth: 1 // wrapped text: its one-line width must not widen the layout
   ```
   Do the same for any long single-line label that may elide.

2. **Buttons that end a window (Close, OK, Cancel, Apply) live in a footer outside the scrolling
   body**, anchored to the bottom. They must be visible whatever the body holds.

3. **The body scrolls.** Put the content in a `StyledFlickable` (`clip: true`,
   `contentHeight: content.implicitHeight`, the content's `width: flickable.width`). A window's
   `contentHeight` is a starting size, not a promise: `Math.min(content + footer + margins, cap)`,
   and `resizable: true`.

4. **Never `anchors.fill` a ColumnLayout and also size the window from its `implicitHeight`.**
   Wrapped text only gets its real (taller) height after the layout has set its width, so the
   window is sized too short and the last row is cut. Use rule 3 instead.

5. **Rows: fixed widths add up.** Sum the `preferredWidth`s, spacings and button texts of the widest
   row against `contentWidth - margins`. Leave room for longer translations (about 30 %): end rows
   with a `Layout.fillWidth` spacer, never with something that only fits by luck.

6. **A muse `FlatButton` with text is at least 132 px wide** (`minWidth: 132`), even for "All" or
   "OK". A row of short buttons quietly adds up to far more than it looks. Give short buttons a
   `Layout.preferredWidth` (or `minWidth`). The Voice settings window's note row was 854 px because
   of two such buttons, and a ColumnLayout can't be narrower than its widest row, so every row in
   the window was pushed past the edge.

7. **Rows that appear or disappear (`visible:` on a mode)** change the height after the window opened.
   That's fine only with rules 2 and 3.

8. **Inline components can't see the file's ids.** A `component Foo: ...` declared in a file has
   its own scope: pass values in as properties.

9. **`foo: foo` binds to itself.** When a child component's property has the same name as the id
   you pass in, the binding reads the child's own property. Name them differently.

10. **Muse popups and menus are made on open and destroyed on close** (never keep them alive: they
   are QObject children of the row they opened from). See TASK-0020 in the tracker.

## The guard: `LayoutOverflowCheck`

`Audacity.UiComponents` has `LayoutOverflowCheck`. Add one per window or panel, pointed at the
scroll area's content and one at the footer:

```qml
LayoutOverflowCheck {
    name: "MyDialog body"
    target: content            // the ColumnLayout inside the StyledFlickable
}

LayoutOverflowCheck {
    name: "MyDialog footer"
    target: footer
    checkHeight: true          // a footer must fit in both directions
}
```

Whenever sizes settle, it walks the target's visible children and logs every one that sticks out:

```
LAYOUT-OVERFLOW MyDialog body: QQuickRowLayout right 854 > 728 (implicit 854); ...
```

Every child of the widest row is reported with its own implicit width; the one whose implicit
width equals the overflow (854 here) is the row to fix.

So after opening a new window (by hand or from a testflow script), check the log for
`LAYOUT-OVERFLOW`. It costs nothing while nothing overflows: one check 0.4 s after the last size
change.

## Example

`src/projectscene/qml/Audacity/ProjectScene/voicemidi/VoiceSettingsDialog.qml` follows all of the
above: a scrolling body, a fixed footer with the status line and Close, width-safe wrapped labels,
and two `LayoutOverflowCheck`s.
