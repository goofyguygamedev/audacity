import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

import Audacity.ProjectScene

StyledPopupView {
    id: root
    objectName: "AddNewTrackPanel"

    contentWidth: trackTypeOpts.width
    contentHeight: trackTypeOpts.height

    property alias popupAnchorItem: root.anchorItem

    signal createTrack(type: int)

    NavigationPanel {
        id: navPanel
        name: "AddNewTrackPopup"
        enabled: root.isOpened
        direction: NavigationPanel.Horizontal
        section: root.navigationSection
    }

    onOpened: {
        Qt.callLater(function () {
            root.repositionWindowIfNeed()
        })
        navPanel.requestActive()
    }

    RowLayout {
        id: trackTypeOpts

        spacing: 10

        Repeater {
            model: [
                {
                    type: TrackType.MONO,
                    icon: IconCode.CIRCLE,
                    text: qsTrc("projectscene", "Mono"),
                    enabled: true
                },
                {
                    type: TrackType.STEREO,
                    icon: IconCode.TWO_CIRCLES,
                    text: qsTrc("projectscene", "Stereo"),
                    enabled: true
                },
                {
                    type: TrackType.LABEL,
                    icon: IconCode.LOOP_IN,
                    text: qsTrc("projectscene", "Label"),
                    enabled: true
                },
                // daw/main: tracks that record from a source, armed when created
                {
                    type: TrackType.MICROPHONE,
                    icon: IconCode.MICROPHONE,
                    //: Add-track option: a track that records from a microphone
                    text: qsTrc("projectscene", "Microphone"),
                    enabled: true
                },
                {
                    type: TrackType.DESKTOP_AUDIO,
                    icon: IconCode.AUDIO,
                    //: Add-track option: a track that records what the computer is playing
                    text: qsTrc("projectscene", "Desktop audio"),
                    enabled: true
                },
                {
                    type: TrackType.MIDI,
                    icon: IconCode.MUSIC_NOTES,
                    //: Add-track option: a track that holds MIDI notes from a keyboard or controller
                    text: qsTrc("projectscene", "MIDI"),
                    enabled: true
                },
                // daw/main: opens the Create random song panel (ADR-0023)
                {
                    type: TrackType.RANDOM_SONG,
                    icon: IconCode.STAR,
                    //: Add-track option: makes a whole song of MIDI tracks at random
                    text: qsTrc("projectscene", "Random song"),
                    enabled: true
                }
            ]

            FlatButton {
                Layout.preferredWidth: 80
                Layout.preferredHeight: 72
                Layout.fillHeight: true
                Layout.margins: 2

                navigation.name: "TrackType" + index
                navigation.panel: navPanel
                navigation.column: index

                accentButton: false
                enabled: modelData.enabled
                icon: modelData.icon
                text: modelData.text
                onClicked: {
                    createTrack(modelData.type)
                    root.close()
                }
            }
        }
    }
}
