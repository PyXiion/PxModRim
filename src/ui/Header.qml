import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

Rectangle {
    id: root
    height: 80
    color: Theme.elevate1
    property var controller: headerController
    property var launchStrategyMenu: null

    function openStrategyMenu() {
        if (!launchStrategyMenu)
            launchStrategyMenu = strategyMenuComponent.createObject(root)
        if (launchStrategyMenu)
            launchStrategyMenu.popup(chevronBtn, 0, chevronBtn.height + 4)
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.bottomMargin: 8
        spacing: 12

        // ── Logo (easter egg: poke it) ──
        Item {
            id: logoBox
            z: 10
            Layout.preferredWidth: 128
            Layout.fillHeight: true

            property int pokes: 0
            property string currentLogo: Theme.logoSource

            function swapLogo() {
                var others = Theme.logoVariants.filter(function (u) { return u !== currentLogo })
                if (others.length > 0)
                    currentLogo = others[Math.floor(Math.random() * others.length)]
            }
            readonly property var quips: [
                "Oh, hello.", "Ow.", "Hey!", "Stop poking me.",
                "Load order: sorted.", "Nothing to see here."
            ]

            Timer {
                id: pokeReset
                interval: 2500
                onTriggered: logoBox.pokes = 0
            }

            Image {
                id: logo
                objectName: "logoImage"
                anchors.fill: parent
                source: logoBox.currentLogo
                fillMode: Image.PreserveAspectFit
                scale: logoArea.pressed ? 0.92 : logoArea.containsMouse ? 1.08 : 1.0
                Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

                transform: Rotation {
                    id: flip
                    origin.x: logo.width / 2
                    origin.y: logo.height / 2
                    axis { x: 0; y: 1; z: 0 }
                    angle: 0
                }

                SequentialAnimation {
                    id: spin
                    NumberAnimation {
                        target: flip
                        property: "angle"
                        from: 0
                        to: 90
                        duration: 300
                        easing.type: Easing.InCubic
                    }
                    ScriptAction { script: logoBox.swapLogo() }
                    NumberAnimation {
                        target: flip
                        property: "angle"
                        from: 90
                        to: 0
                        duration: 300
                        easing.type: Easing.OutCubic
                    }
                }
            }

            MouseArea {
                id: logoArea
                anchors.centerIn: parent
                width: logo.paintedWidth
                height: logo.paintedHeight
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    logoBox.pokes += 1
                    pokeReset.restart()
                    if (logoBox.pokes >= 10) {
                        bubble.show("Fine. Have a crab. 🦀")
                        logoBox.pokes = 0
                    } else {
                        bubble.show(logoBox.quips[Math.min(logoBox.pokes - 1, logoBox.quips.length - 1)])
                    }
                    spin.restart()
                }
            }

            Loader {
                id: bubble
                active: false
                anchors.left: parent.right
                anchors.verticalCenter: parent.verticalCenter
                z: 10

                function show(message) {
                    active = true
                    item.show(message)
                }

                sourceComponent: Rectangle {
                    id: speech
                    function show(message) {
                        bubbleText.text = message
                        opacity = 1
                        bubbleFade.restart()
                    }
                    width: bubbleText.implicitWidth + 20
                    height: bubbleText.implicitHeight + 12
                    radius: Theme.radiusXs
                    color: Theme.elevate3
                    border.color: Theme.primary
                    border.width: 1
                    opacity: 0
                    visible: opacity > 0

                    Text {
                        id: bubbleText
                        anchors.centerIn: parent
                        color: Theme.textMain
                        font.pixelSize: Theme.fontSizeSm
                        font.family: Theme.fontFamily
                    }

                    SequentialAnimation {
                        id: bubbleFade
                        PauseAnimation { duration: 1400 }
                        NumberAnimation { target: speech; property: "opacity"; to: 0; duration: 300 }
                    }
                }
            }
        }


        // ── Text column ──
        ColumnLayout {
            Layout.alignment: Qt.AlignVCenter
            spacing: 0

            Text {
                text: "RimWorld Mod Manager"
                color: Theme.textMuted
                font.pixelSize: Theme.fontSizeXs
                font.family: Theme.fontFamily
            }

            Text {
                text: "v" + root.controller.appVersion
                color: Theme.textDim
                font.pixelSize: Theme.fontSizeXs
                font.family: Theme.fontFamily
            }
        }

        // ── Workshop progress (centre; idle = empty) ──
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ColumnLayout {
                id: downloadsProgress
                visible: root.controller.downloadsBusy && root.controller.downloadsProgressShown
                anchors.centerIn: parent
                width: Math.min(parent.width, 360)
                spacing: 6

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: root.controller.downloadsText
                    color: Theme.textMuted
                    elide: Text.ElideRight
                    font.pixelSize: Theme.fontSizeSm
                    font.family: Theme.fontFamily
                }

                PxProgressBar {
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(root.controller.downloadsTotal, 1)
                    value: root.controller.downloadsValue
                    indeterminate: root.controller.downloadsTotal <= 0
                }
            }

            ColumnLayout {
                visible: !downloadsProgress.visible && root.controller.taskText !== ""
                anchors.centerIn: parent
                width: Math.min(parent.width, 360)
                spacing: 6

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: root.controller.taskText
                    color: Theme.textMuted
                    elide: Text.ElideRight
                    font.pixelSize: Theme.fontSizeSm
                    font.family: Theme.fontFamily
                }

                PxProgressBar {
                    Layout.fillWidth: true
                    indeterminate: true
                }
            }

            MouseArea {
                anchors.fill: downloadsProgress
                visible: downloadsProgress.visible
                cursorShape: Qt.PointingHandCursor
                onClicked: root.controller.openDownloads()
                ToolTip.text: "Open Downloads"
                ToolTip.visible: containsMouse
                hoverEnabled: true
            }
        }

        // ── Buttons column ──
        ColumnLayout {
            Layout.alignment: Qt.AlignVCenter
            spacing: 8

            // Window controls (top row)
            Row {
                Layout.alignment: Qt.AlignRight
                spacing: 6
                visible: root.controller.isFrameless

                PxButton {
                    variant: "ghost"
                    iconName: "minimize"
                    ToolTip.text: "Minimize"
                    onClicked: root.controller.minimize()
                }

                PxButton {
                    variant: "ghost"
                    iconName: root.controller.maximized ? "restore" : "maximize"
                    ToolTip.text: root.controller.maximized ? "Restore" : "Maximize"
                    onClicked: root.controller.maximize()
                }

                PxButton {
                    variant: "danger"
                    iconName: "close"
                    ToolTip.text: "Close"
                    onClicked: root.controller.closeWindow()
                }
            }

            // Action buttons (bottom row)
            Row {
                Layout.alignment: Qt.AlignRight
                spacing: 6

                PxButton {
                    iconName: "save"
                    iconColor: root.controller.unsavedChanges ? Theme.warning : "transparent"
                    ToolTip.text: root.controller.tooltips.save || "Save"
                    onClicked: root.controller.save()

                    Rectangle {
                        visible: root.controller.unsavedChanges
                        width: 8; height: 8
                        radius: Theme.radiusXs
                        color: Theme.warning
                        border.width: 2
                        border.color: Theme.elevate3
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.topMargin: 4
                        anchors.rightMargin: 4
                    }
                }

                PxButton {
                    variant: "primary"
                    iconName: "sort"
                    ToolTip.text: root.controller.tooltips.sort || "Auto-sort"
                    onClicked: root.controller.autoSort()
                }

                PxButton {
                    iconName: "refresh"
                    ToolTip.text: root.controller.tooltips.refresh || "Refresh"
                    onClicked: root.controller.refresh()
                }

                PxButton {
                    visible: root.controller.downloadsAvailable
                    variant: root.controller.downloadsBusy ? "danger" : "secondary"
                    iconName: root.controller.downloadsBusy ? "close" : "download"
                    ToolTip.text: root.controller.downloadsBusy ? "Stop download" : (root.controller.tooltips.update_mods || "Update downloaded mods")
                    onClicked: root.controller.updateMods()
                }

                // ── Launch split-button ──
                Row {
                    spacing: 1

                    PxButton {
                        variant: "success"
                        iconName: "play"
                        text: root.controller.launchState === "launching" ? "Launching\u2026"
                            : root.controller.launchState === "running" ? "Running" : "Play"
                        enabled: root.controller.launchState === "idle"
                        ToolTip.text: root.controller.launchState === "running" ? "Game is running" : "Launch game"
                        onClicked: root.controller.launch()
                    }

                    PxButton {
                        id: chevronBtn
                        objectName: "launchStrategyButton"
                        variant: "success"
                        iconName: "chevron-down"
                        ToolTip.text: "Launch strategy"
                        onClicked: root.openStrategyMenu()
                    }
                }
            }
        }
    }

    // ── Dropdown menu (created on first open, children of root) ──
    Component {
        id: strategyMenuComponent

        PxMenu {
            objectName: "launchStrategyMenu"

            Repeater {
                model: root.controller.strategies

                PxMenuItem {
                    required property var modelData
                    text: modelData.label
                    checkable: true
                    checked: root.controller.strategyIndex === modelData.index
                    onTriggered: root.controller.setStrategy(modelData.index)
                }
            }
        }
    }

    // ── Bottom border ──
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.border
    }

    // ── Drag region (behind buttons, z: -1) ──
    MouseArea {
        anchors.fill: parent
        z: -1
        acceptedButtons: Qt.LeftButton
        onPressed: root.controller.dragStarted()
        onDoubleClicked: root.controller.maximize()

        cursorShape: root.controller.isFrameless ? Qt.OpenHandCursor : Qt.ArrowCursor
    }
}
