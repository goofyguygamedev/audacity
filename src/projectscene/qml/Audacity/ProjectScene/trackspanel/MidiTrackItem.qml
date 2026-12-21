/*
* Audacity: A Digital Audio Editor
*
* daw/main: header of a MIDI track: mute, solo, record arm and the MIDI input device
*/
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene
import Audacity.UiComponents

import "audio"

TrackItem {
    id: root

    //! The mouse is over the piano keys, or over the controls while they can scroll:
    //! the tracks list then leaves the wheel to them
    property bool pianoHovered: false
    property bool controlsHovered: false
    readonly property bool wheelTakenByHeader: pianoHovered || controlsHovered

    // The piano keyboard, lined up with the note rows of the lane
    rightSideContainerWidth: 44
    rightSideContainerComponent: Component {
        PianoKeysView {
            width: parent ? parent.width : 44
            height: parent ? parent.height : 0
            trackId: Boolean(root.item) ? root.item.trackId : -1
            Component.onCompleted: init()

            HoverHandler {
                onHoveredChanged: root.pianoHovered = hovered
            }
        }
    }

    extraControlsComponent: Component {
        // The controls scroll in a small zone when the track is too short to show them all
        Item {
            id: scrollZone

            //! Room between the top of the controls and the bottom of the track
            property real topInTrack: 0
            readonly property real available: Math.max(0, root.height - topInTrack - 8)
            readonly property bool overflows: controlsColumn.implicitHeight > available + 1

            implicitHeight: Math.min(controlsColumn.implicitHeight, available)

            //! The track height that shows every control without scrolling: the default height of MIDI
            //! tracks (a new track, reset and expand use it)
            readonly property int fullHeight: Math.ceil(topInTrack + controlsColumn.implicitHeight + 8)
            onFullHeightChanged: reportFullHeight()

            function measure() {
                topInTrack = scrollZone.mapToItem(root, 0, 0).y
                reportFullHeight()
            }
            function reportFullHeight() {
                if (topInTrack > 0 && controlsColumn.implicitHeight > 0 && !root.collapsed) {
                    root.trackViewState.setHeaderContentHeight(fullHeight)
                }
            }
            Component.onCompleted: Qt.callLater(measure)

            Connections {
                target: root
                function onCollapsedChanged() {
                    Qt.callLater(scrollZone.measure)
                }
            }

            opacity: root.collapsed ? 0 : 1
            visible: opacity !== 0
            Behavior on opacity {
                OpacityAnimator {
                    duration: 100
                }
            }

            Flickable {
                id: controlsFlickable

                anchors.fill: parent
                clip: true
                contentHeight: controlsColumn.implicitHeight
                contentWidth: width
                boundsBehavior: Flickable.StopAtBounds
                interactive: scrollZone.overflows

                ScrollBar.vertical: StyledScrollBar {
                    policy: scrollZone.overflows ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                }

                // The tracks list leaves the wheel to this zone while it can scroll
                HoverHandler {
                    onHoveredChanged: root.controlsHovered = hovered && scrollZone.overflows
                }

                ColumnLayout {
                    id: controlsColumn

                    width: controlsFlickable.width - (scrollZone.overflows ? 8 : 0)
                    spacing: 2

                    // The track's own key, and octave down/up (the key stays)
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        StyledDropdown {
                            Layout.fillWidth: true

                            model: Boolean(root.item) ? root.item.trackKeys : []
                            currentIndex: Boolean(root.item) ? root.item.trackKeyIndex : 0

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: root.extraControlsNavigationStart + 1
                            //: Accessibility name of a MIDI track's key dropdown
                            navigation.accessible.name: qsTrc("projectscene", "Track key")

                            onActivated: function (index, value) {
                                if (Boolean(root.item)) {
                                    root.item.chooseTrackKey(index)
                                }
                            }
                        }

                        FlatButton {
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24

                            icon: IconCode.ARROW_DOWN
                            //: Tooltip of a button in a MIDI track header
                            toolTipTitle: qsTrc("projectscene", "Octave down")
                            //: Tooltip description of a button in a MIDI track header
                            toolTipDescription: root.item && root.item.voiceInput
                                                //: Track header octave button on a track played by voice
                                                ? qsTrc("projectscene", "Move this track's notes and your voice down an octave. More in the track menu › Transpose")
                                                : qsTrc("projectscene", "Move this track's notes down an octave. More in the track menu › Transpose")

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: root.extraControlsNavigationStart + 1
                            navigation.accessible.name: qsTrc("projectscene", "Octave down")

                            onClicked: {
                                if (Boolean(root.item)) {
                                    root.item.transposeTrack(-12)
                                }
                            }
                        }

                        FlatButton {
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24

                            icon: IconCode.ARROW_UP
                            //: Tooltip of a button in a MIDI track header
                            toolTipTitle: qsTrc("projectscene", "Octave up")
                            //: Tooltip description of a button in a MIDI track header
                            toolTipDescription: root.item && root.item.voiceInput
                                                //: Track header octave button on a track played by voice
                                                ? qsTrc("projectscene", "Move this track's notes and your voice up an octave. More in the track menu › Transpose")
                                                : qsTrc("projectscene", "Move this track's notes up an octave. More in the track menu › Transpose")

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: root.extraControlsNavigationStart + 1
                            navigation.accessible.name: qsTrc("projectscene", "Octave up")

                            onClicked: {
                                if (Boolean(root.item)) {
                                    root.item.transposeTrack(12)
                                }
                            }
                        }
                    }

                    // Show all notes / zoomed in, and the track's tempo (linked to the project or its own)
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        FlatToggleButton {
                            Layout.preferredWidth: 20
                            Layout.preferredHeight: 20

                            icon: IconCode.ZOOM_TOGGLE
                            checked: Boolean(root.item) ? root.item.fitAllNotes : true

                            //: Tooltip of the toggle in a MIDI track header
                            toolTipTitle: qsTrc("projectscene", "Show all notes")
                            //: Tooltip description of the toggle in a MIDI track header
                            toolTipDescription: qsTrc("projectscene", "Off: zoom in, then scroll the keyboard or Ctrl+scroll to zoom")

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: root.extraControlsNavigationStart
                            navigation.accessible.name: qsTrc("projectscene", "Show all notes")
                            navigation.accessible.role: MUAccessible.CheckBox

                            onToggled: {
                                if (Boolean(root.item)) {
                                    root.item.fitAllNotes = !checked
                                }
                            }
                        }


                        // Linked: the track follows the project tempo; unlinked: it keeps its own, editable here
                        FlatToggleButton {
                            Layout.preferredWidth: 20
                            Layout.preferredHeight: 20

                            icon: IconCode.LINK
                            checked: Boolean(root.item) ? root.item.tempoLinked : true

                            toolTipTitle: checked
                                          //: Tooltip of a MIDI track's tempo link button (linked)
                                          ? qsTrc("projectscene", "Tempo follows the project")
                                          //: Tooltip of a MIDI track's tempo link button (unlinked)
                                          : qsTrc("projectscene", "Track has its own tempo")
                            //: Tooltip description of a MIDI track's tempo link button
                            toolTipDescription: qsTrc("projectscene", "Click to unlink and set this track's own BPM, or to link it back to the project tempo")

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: root.extraControlsNavigationStart + 2
                            //: Accessibility name of a MIDI track's tempo link button
                            navigation.accessible.name: qsTrc("projectscene", "Link tempo to project")
                            navigation.accessible.role: MUAccessible.CheckBox

                            onToggled: {
                                if (Boolean(root.item)) {
                                    root.item.tempoLinked = !checked
                                }
                            }
                        }

                        BPM {
                            enabled: Boolean(root.item) ? !root.item.tempoLinked : false
                            opacity: enabled ? 1.0 : 0.55
                            value: Boolean(root.item) ? root.item.trackTempo : 120

                            onValueChangeRequested: function (newValue) {
                                if (Boolean(root.item)) {
                                    root.item.setTrackTempo(newValue)
                                }
                            }
                        }
                    }

                    // Volume and pan, like an audio track
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        PanKnob {
                            id: panKnob

                            value: Boolean(root.item) ? root.item.pan : 0

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: root.extraControlsNavigationStart + 3
                            navigation.enabled: !root.collapsed
                            navigation.accessible.name: qsTrc("projectscene", "Pan")

                            onNewPanRequested: function (newValue, completed) {
                                if (Boolean(root.item)) {
                                    root.item.setPan(newValue, completed)
                                }
                            }
                        }

                        VolumeSlider {
                            id: volumeSlider

                            Layout.fillWidth: true

                            value: Boolean(root.item) ? root.item.volumeLevel : 0

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: panKnob.navigation.order + 1
                            navigation.enabled: !root.collapsed
                            navigation.accessible.name: qsTrc("projectscene", "Track volume")

                            onNewVolumeRequested: function (newValue, completed) {
                                if (Boolean(root.item)) {
                                    root.item.setVolumeLevel(newValue, completed)
                                }
                            }
                        }
                    }

                    // Preset patterns (inserted at the play position) and "Load MIDI file…"
                    RowLayout {
                        Layout.fillWidth: true

                        // A menu with one submenu per genre
                        DropdownWithTitle {
                            id: patternDropdown

                            Layout.fillWidth: true
                            Layout.preferredHeight: 30

                            allowOptionToggle: false
                            //: Title of a MIDI track's pattern picker
                            current: qsTrc("projectscene", "Add pattern…")
                            model: Boolean(root.item) ? root.item.patternMenu : []
                            previewingId: Boolean(root.item) ? root.item.previewingPatternId : ""
                            // Each genre's patterns are read when its submenu opens
                            subMenuProvider: function (itemId) {
                                return Boolean(root.item) ? root.item.subMenu(itemId) : []
                            }

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: root.extraControlsNavigationStart
                            navigation.enabled: !root.collapsed
                            //: Accessibility name of a MIDI track's pattern picker
                            dropdownAccessibleName: qsTrc("projectscene", "Add pattern")

                            onHandleMenuItem: function (itemId) {
                                if (Boolean(root.item)) {
                                    root.item.handlePatternMenuItem(itemId)
                                }
                            }

                            // The star and play button next to each pattern; the preview stops when the menu closes
                            onFavouriteMenuItem: function (itemId) {
                                if (root.item) {
                                    root.item.toggleFavourite(itemId)
                                }
                            }
                            onPreviewMenuItem: function (itemId) {
                                if (Boolean(root.item)) {
                                    root.item.togglePatternPreview(itemId)
                                }
                            }

                            onIsOpenedChanged: {
                                if (!Boolean(root.item)) {
                                    return
                                }
                                if (isOpened) {
                                    root.item.preparePatternPreview()
                                } else {
                                    root.item.stopPatternPreview()
                                }
                            }
                        }

                        Loader {
                            sourceComponent: trackControlButtons
                        }
                    }

                    // The SoundFont ("sound file") and the instrument in it; each has a play button
                    DropdownWithTitle {
                        id: soundFontDropdown

                        Layout.fillWidth: true
                        Layout.preferredHeight: 30

                        allowOptionToggle: false
                        current: Boolean(root.item) ? root.item.soundFontName : ""
                        model: Boolean(root.item) ? root.item.soundFontMenu : []
                        previewingId: Boolean(root.item) ? root.item.previewingSoundId : ""

                        navigation.panel: root.headerNavigationPanel
                        navigation.order: root.headerTrailingControlsNavigationEnd + 1
                        navigation.enabled: visible
                        //: Accessibility name of a MIDI track's sound (SoundFont) dropdown
                        dropdownAccessibleName: qsTrc("projectscene", "Sound")

                        onHandleMenuItem: function (itemId) {
                            if (Boolean(root.item)) {
                                root.item.handleSoundFontMenuItem(itemId)
                            }
                        }

                        // Plays a scale and a chord with the track's instrument in that SoundFont
                        onFavouriteMenuItem: function (itemId) {
                            if (root.item) {
                                root.item.toggleFavourite(itemId)
                            }
                        }
                        onPreviewMenuItem: function (itemId) {
                            if (Boolean(root.item)) {
                                root.item.toggleSoundPreview(itemId)
                            }
                        }

                        onIsOpenedChanged: {
                            if (Boolean(root.item) && !isOpened) {
                                root.item.stopSoundPreview()
                            }
                        }
                    }

                    // The instruments in one submenu per family (Piano … Sound FX, Drum Kits)
                    DropdownWithTitle {
                        id: instrumentDropdown

                        Layout.fillWidth: true
                        Layout.preferredHeight: 30

                        allowOptionToggle: false
                        current: Boolean(root.item) ? root.item.instrumentName : ""
                        model: Boolean(root.item) ? root.item.instrumentMenu : []
                        previewingId: Boolean(root.item) ? root.item.previewingSoundId : ""
                        // A family's instruments are read when its submenu opens
                        subMenuProvider: function (itemId) {
                            return Boolean(root.item) ? root.item.subMenu(itemId) : []
                        }

                        navigation.panel: root.headerNavigationPanel
                        navigation.order: root.headerTrailingControlsNavigationEnd + 2
                        navigation.enabled: visible
                        //: Accessibility name of a MIDI track's instrument picker
                        dropdownAccessibleName: qsTrc("projectscene", "Instrument")

                        onHandleMenuItem: function (itemId) {
                            if (Boolean(root.item)) {
                                root.item.stopSoundPreview()
                                root.item.handleInstrumentMenuItem(itemId)
                            }
                        }

                        // The play button next to each instrument: a scale and a chord (a beat on drum kits)
                        onFavouriteMenuItem: function (itemId) {
                            if (root.item) {
                                root.item.toggleFavourite(itemId)
                            }
                        }
                        onPreviewMenuItem: function (itemId) {
                            if (Boolean(root.item)) {
                                root.item.toggleSoundPreview(itemId)
                            }
                        }

                        onIsOpenedChanged: {
                            if (!Boolean(root.item)) {
                                return
                            }
                            if (isOpened) {
                                root.item.prepareSoundPreview()
                            } else {
                                root.item.stopSoundPreview()
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        StyledDropdown {
                            id: inputDropdown

                            Layout.fillWidth: true

                            model: Boolean(root.item) ? root.item.inputDevices : []
                            currentIndex: Boolean(root.item) ? root.item.inputDeviceIndex : 0

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: root.headerTrailingControlsNavigationEnd + 3
                            //: Accessibility name of the MIDI track input device dropdown
                            navigation.accessible.name: qsTrc("projectscene", "MIDI input device")

                            onActivated: function (index, value) {
                                if (Boolean(root.item)) {
                                    root.item.inputDeviceIndex = index
                                }
                            }
                        }

                        // daw/main: Voice settings (ADR-0030), only while the input is the voice
                        FlatButton {
                            id: voiceSettingsButton

                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 28
                            visible: Boolean(root.item) && root.item.voiceInput
                            icon: IconCode.SETTINGS_COG
                            //: Tooltip of the button that opens the voice input settings of a MIDI track
                            toolTipTitle: qsTrc("projectscene", "Voice settings")

                            navigation.panel: root.headerNavigationPanel
                            navigation.order: root.headerTrailingControlsNavigationEnd + 4

                            onClicked: {
                                if (voicePopupLoader.active && voicePopupLoader.item && voicePopupLoader.item.isOpened) {
                                    voicePopupLoader.item.close()
                                    return
                                }
                                voicePopupLoader.active = true
                                voicePopupLoader.item.open()
                            }

                            // Made on open and destroyed on close (never keep muse popups alive)
                            Loader {
                                id: voicePopupLoader

                                active: false
                                sourceComponent: VoiceSettingsPopup {
                                    placementPolicies: PopupView.PreferLeft
                                    onClosed: Qt.callLater(function () {
                                        voicePopupLoader.active = false
                                    })
                                }
                            }
                        }
                    }

                    // daw/main: the track's realtime effect stack, as on audio tracks
                    FlatButton {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 24

                        text: qsTrc("projectscene", "Effects")
                        toolTipDescription: qsTrc("projectscene", "Opens effects panel")

                        navigation.panel: root.headerNavigationPanel
                        navigation.order: root.headerTrailingControlsNavigationEnd + 5

                        onClicked: {
                            root.openEffectsRequested()
                        }
                    }
                }
            }
        }
    }

    Component {
        id: trackControlButtons

        RowLayout {
            spacing: 4

            FlatToggleButton {
                id: muteButton

                Layout.preferredWidth: 20
                Layout.preferredHeight: Layout.preferredWidth

                icon: IconCode.MUTE
                checked: Boolean(root.item) ? root.item.muted : false

                navigation.panel: root.headerNavigationPanel
                navigation.order: root.headerTrailingControlsNavigationStart
                navigation.accessible.name: qsTrc("projectscene", "Mute")
                navigation.accessible.role: MUAccessible.CheckBox

                onToggled: {
                    if (Boolean(root.item)) {
                        root.item.muted = !checked
                    }
                }
            }

            FlatToggleButton {
                id: soloButton

                Layout.preferredWidth: 20
                Layout.preferredHeight: Layout.preferredWidth

                icon: IconCode.SOLO
                checked: Boolean(root.item) ? root.item.solo : false

                navigation.panel: root.headerNavigationPanel
                navigation.order: muteButton.navigation.order + 1
                navigation.accessible.name: qsTrc("projectscene", "Solo")
                navigation.accessible.role: MUAccessible.CheckBox

                onToggled: {
                    if (Boolean(root.item)) {
                        root.item.solo = !checked
                    }
                }
            }

            FlatToggleButton {
                id: armButton

                Layout.preferredWidth: 20
                Layout.preferredHeight: Layout.preferredWidth

                icon: IconCode.RECORD_FILL
                checkedColor: ui.theme.extra["record_color"]
                checked: Boolean(root.item) ? root.item.armed : false

                toolTipTitle: qsTrc("projectscene", "Arm for recording")
                //: Tooltip of the record arm button in a MIDI track header
                toolTipDescription: qsTrc("projectscene", "Record MIDI into this track (coming soon)")

                navigation.panel: root.headerNavigationPanel
                navigation.order: soloButton.navigation.order + 1
                navigation.accessible.name: qsTrc("projectscene", "Record arm")
                navigation.accessible.role: MUAccessible.CheckBox

                onToggled: {
                    if (Boolean(root.item)) {
                        root.item.armed = !checked
                    }
                }

                Component.onCompleted: {
                    root.headerTrailingControlsNavigationEnd = Qt.binding(function () {
                        return armButton.navigation.order
                    })
                }
            }
        }
    }
}
