import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Slim window header: draggable background, compact logo easter egg, active
// profile switcher, centered download/task progress, primary mod actions and
// inline frameless window controls.
Rectangle {
    id: root

    property var controller: typeof headerController !== "undefined"
                             ? headerController : null
    property var launchStrategyMenu: null

    readonly property var c: controller
    readonly property bool unsaved: c && c.unsavedChanges === true
    readonly property bool busy: c && c.downloadsBusy === true
    readonly property bool progressShown: c ? c.downloadsProgressShown !== false : true
    readonly property string task: c && c.taskText ? c.taskText : ""
    // Downloads own the bar while they run; otherwise mod reload progress
    // shows through taskValue/taskTotal.
    readonly property bool downloadsActive: root.busy && root.progressShown
    readonly property int barValue: downloadsActive
                                    ? (c ? c.downloadsValue : 0)
                                    : (c ? c.taskValue : 0)
    readonly property int barTotal: downloadsActive
                                    ? (c ? c.downloadsTotal : 0)
                                    : (c ? c.taskTotal : 0)
    readonly property bool frameless: c ? c.isFrameless !== false : true
    readonly property string launchLabel: {
        if (!c)
            return "Play"
        if (c.launchState === "launching")
            return "Launching…"
        if (c.launchState === "running")
            return "Running"
        return "Play"
    }

    implicitHeight: 58
    color: Theme.elevate1

    function profileName() {
        return c && c.activeProfileName ? c.activeProfileName : "Default"
    }

    function openStrategyMenu() {
        if (!launchStrategyMenu)
            launchStrategyMenu = strategyMenuComponent.createObject(root)
        if (launchStrategyMenu)
            launchStrategyMenu.popup(strategyChevron,
                                     strategyChevron.width
                                     - Math.max(launchStrategyMenu.width,
                                                launchStrategyMenu.implicitWidth),
                                     strategyChevron.height)
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 8
        anchors.topMargin: 8
        anchors.bottomMargin: 8
        spacing: 8

        // ── Logo (easter egg: poke it) ──
        Item {
            id: logoBox
            z: 2
            Layout.preferredWidth: 100
            Layout.fillHeight: true

            property int pokes: 0
            property string currentLogo: Theme.logoSource

            function swapLogo() {
                const others = Theme.logoVariants.filter(function (u) {
                    return u !== currentLogo
                })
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
                Behavior on scale {
                    NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                }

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
                        bubble.show(logoBox.quips[Math.min(
                                        logoBox.pokes - 1, logoBox.quips.length - 1)])
                    }
                    spin.restart()
                }
            }

            Loader {
                active: logoArea.containsMouse && !!root.c
                sourceComponent: PxToolTip {
                    parent: logoArea
                    visible: true
                    text: "PxModRim v" + root.c.appVersion
                }
            }

            Loader {
                id: bubble
                active: false
                anchors.left: parent.right
                anchors.verticalCenter: parent.verticalCenter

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
                        textFormat: Text.PlainText
                    }

                    SequentialAnimation {
                        id: bubbleFade
                        PauseAnimation { duration: 1400 }
                        NumberAnimation {
                            target: speech
                            property: "opacity"
                            to: 0
                            duration: 300
                        }
                    }
                }
            }
        }

        // ── Profile quick-switcher ──
        Rectangle {
            id: profilePill
            visible: !!(root.c && typeof root.c.requestProfiles === "function")
            Layout.preferredHeight: 28
            Layout.preferredWidth: profileRow.implicitWidth + 20
            radius: Theme.radiusPill
            color: profileArea.containsMouse ? Theme.elevate4 : Theme.elevate3
            border.width: 1
            border.color: profileArea.containsMouse ? Theme.primary : Theme.border

            Behavior on color {
                ColorAnimation { duration: 100 }
            }

            Row {
                id: profileRow
                anchors.centerIn: parent
                spacing: 6

                Image {
                    width: 14
                    height: 14
                    y: (parent.height - height) / 2
                    sourceSize.width: 14
                    sourceSize.height: 14
                    source: "image://icons/mods?color=" + encodeURIComponent(Theme.textMuted)
                }

                Text {
                    width: Math.min(implicitWidth, 132)
                    text: root.profileName()
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: Theme.textMain
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                    font.weight: Font.Medium
                    verticalAlignment: Text.AlignVCenter
                }

                Image {
                    width: 10
                    height: 10
                    y: (parent.height - height) / 2
                    sourceSize.width: 10
                    sourceSize.height: 10
                    source: "image://icons/chevron-down?color=" + encodeURIComponent(Theme.textMuted)
                }
            }

            MouseArea {
                id: profileArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: if (root.c && root.c.requestProfiles)
                               root.c.requestProfiles()
            }

            Loader {
                active: profileArea.containsMouse
                sourceComponent: PxToolTip {
                    parent: profileArea
                    visible: true
                    text: "Switch active profile"
                }
            }
        }

        // ── Centered progress / background task ──
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Column {
                anchors.centerIn: parent
                width: Math.min(parent.width, 420)
                spacing: 4
                visible: (root.busy && root.progressShown) || root.task.length > 0

                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.busy && root.progressShown
                          ? (root.c && root.c.downloadsText
                             ? root.c.downloadsText : "Updating mods…")
                          : root.task
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                }

                PxProgressBar {
                    objectName: "headerProgressBar"
                    width: parent.width
                    visible: root.busy || root.task.length > 0
                    from: 0
                    to: Math.max(root.barTotal, 1)
                    value: root.barValue
                    indeterminate: root.barTotal <= 0
                }
            }

            MouseArea {
                id: progressArea
                anchors.fill: parent
                enabled: root.busy && root.progressShown
                hoverEnabled: enabled
                cursorShape: Qt.PointingHandCursor
                onClicked: if (root.c) root.c.openDownloads()
            }

            Loader {
                active: progressArea.enabled && progressArea.containsMouse
                sourceComponent: PxToolTip {
                    parent: progressArea
                    visible: true
                    text: "Open Downloads"
                }
            }
        }

        // ── Mod actions ──
        Item {
            Layout.preferredWidth: saveButton.implicitWidth
            Layout.preferredHeight: saveButton.implicitHeight

            PxButton {
                id: saveButton
                anchors.fill: parent
                text: "Save"
                iconName: "save"
                variant: root.unsaved ? "primary" : "secondary"
                iconColor: root.unsaved ? Theme.warning : "transparent"
                tooltip: "Save mod list (Ctrl+S)"
                onClicked: if (root.c) root.c.save()
            }

            Rectangle {
                visible: root.unsaved
                width: 7
                height: 7
                radius: width / 2
                color: Theme.warning
                border.width: 1
                border.color: Theme.elevate1
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.topMargin: 3
                anchors.rightMargin: 3
            }
        }

        PxButton {
            text: "Sort"
            iconName: "sort"
            variant: "primary"
            tooltip: "Auto-sort mods"
            onClicked: if (root.c) root.c.autoSort()
        }

        Row {
            spacing: -1

            PxButton {
                topRightRadius: 0
                bottomRightRadius: 0
                z: hovered || visualFocus ? 1 : 0
                iconName: "refresh"
                tooltip: "Refresh mods (F5)"
                onClicked: if (root.c) root.c.refresh()
            }

            PxButton {
                id: refreshChevron
                topLeftRadius: 0
                bottomLeftRadius: 0
                z: hovered || visualFocus ? 1 : 0
                iconName: "chevron-down"
                implicitWidth: 24
                tooltip: "Refresh options"
                onClicked: refreshMenu.popup(refreshChevron, 0, refreshChevron.height)
            }
        }

        PxButton {
            visible: root.c && root.c.downloadsAvailable
            variant: root.c && root.c.downloadsBusy ? "danger" : "secondary"
            iconName: root.c && root.c.downloadsBusy ? "close" : "download"
            tooltip: root.c && root.c.downloadsBusy
                     ? "Stop download" : "Update downloaded mods"
            onClicked: if (root.c) root.c.updateMods()
        }

        // ── Launch split-button ──
        Row {
            spacing: -1

            PxButton {
                id: playBtn
                topRightRadius: 0
                bottomRightRadius: 0
                z: hovered || visualFocus ? 1 : 0
                variant: "success"
                iconName: "play"
                text: root.launchLabel
                enabled: !root.c || root.c.launchState === "idle"
                tooltip: root.c && root.c.launchState === "running"
                         ? "Game is running" : "Launch game"
                onClicked: if (root.c) root.c.launch()
            }

            PxButton {
                id: strategyChevron
                objectName: "launchStrategyButton"
                topLeftRadius: 0
                bottomLeftRadius: 0
                z: hovered || visualFocus ? 1 : 0
                variant: "success"
                iconName: "chevron-down"
                implicitWidth: 24
                tooltip: "Launch strategy"
                onClicked: root.openStrategyMenu()

                Rectangle {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: 1
                    height: 18
                    color: Qt.rgba(0, 0, 0, 0.24)
                    visible: !playBtn.hovered && !strategyChevron.hovered
                }
            }
        }

        // ── Inline window controls ──
        Row {
            visible: root.frameless
            spacing: 2

            PxButton {
                variant: "ghost"
                iconName: "minimize"
                tooltip: "Minimize"
                onClicked: if (root.c) root.c.minimize()
            }

            PxButton {
                variant: "ghost"
                iconName: root.c && root.c.maximized ? "restore" : "maximize"
                tooltip: root.c && root.c.maximized ? "Restore" : "Maximize"
                onClicked: if (root.c) root.c.maximize()
            }

            PxButton {
                variant: "danger"
                iconName: "close"
                tooltip: "Close"
                onClicked: if (root.c) root.c.closeWindow()
            }
        }
    }

    Component {
        id: strategyMenuComponent

        PxMenu {
            objectName: "launchStrategyMenu"

            Repeater {
                model: root.c ? root.c.strategies : []

                PxMenuItem {
                    required property var modelData
                    text: modelData.label
                    checkable: true
                    checked: root.c && root.c.strategyIndex === modelData.index
                    onTriggered: if (root.c) root.c.setStrategy(modelData.index)
                }
            }
        }
    }

    PxMenu {
        id: refreshMenu
        objectName: "refreshMenu"

        PxMenuItem {
            text: "Refresh mods"
            onTriggered: if (root.c) root.c.refresh()
        }
        PxMenuItem {
            text: "Full mod rescan"
            onTriggered: if (root.c && root.c.fullRescan) root.c.fullRescan()
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.border
    }

    // Drag region, behind the interactive controls.
    MouseArea {
        anchors.fill: parent
        z: -1
        acceptedButtons: Qt.LeftButton
        onPressed: if (root.c) root.c.dragStarted()
        onDoubleClicked: if (root.c) root.c.maximize()
        cursorShape: root.frameless ? Qt.OpenHandCursor : Qt.ArrowCursor
    }
}
