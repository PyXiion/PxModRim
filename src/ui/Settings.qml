import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

Rectangle {
    id: root
    objectName: "settingsRoot"

    color: Theme.elevate2

    property int tab: 0
    readonly property var initial: settings.initial

    function values() {
        return {
            game: game.text.trim(),
            local: local.text.trim(),
            workshop: workshop.text.trim(),
            config: configFolder.text.trim(),
            compact: compact.checked,
            uiScale: uiScale.currentValue,
            launchArgs: launchArgs.text.trim(),
            launchWrapper: launchWrapper.text.trim(),
            afterLaunch: afterLaunch.currentValue,
            confirmErrors: confirmErrors.checked,
            confirmUnsaved: confirmUnsaved.checked,
            confirmRunning: confirmRunning.checked,
            useAltIds: useAltIds.checked,
            checkMissing: checkMissing.checked,
            useCommunity: useCommunity.checked,
            skipSortPreview: skipSortPreview.checked
        }
    }

    Connections {
        target: settings
        function onPathPicked(key, path) {
            const fields = { game: game, local: local, workshop: workshop, config: configFolder }
            if (fields[key])
                fields[key].text = path
            if (key === "game" && local.text === "") {
                const candidate = settings.localCandidate(path)
                if (candidate)
                    local.text = candidate
            }
        }
    }

    component FormLabel: Text {
        Layout.preferredWidth: 150
        color: Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeMd
    }
    component FormHint: Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    component Group: Rectangle {
        default property alias content: body.data
        property string title: ""

        Layout.fillWidth: true
        implicitHeight: body.implicitHeight + 52
        color: "transparent"

        Text {
            x: 16
            y: 12
            text: parent.title
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.Bold
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 0.5
        }

        ColumnLayout {
            id: body
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            anchors.topMargin: 36
            spacing: 10
        }
    }

    component PathRow: RowLayout {
        property string label: ""
        property string key: ""
        property alias text: field.text

        Layout.fillWidth: true
        spacing: 8

        FormLabel { text: parent.label }
        PxTextField {
            id: field
            Layout.fillWidth: true
            monospace: true
            Accessible.name: parent.label
        }
        PxButton {
            text: "Browse…"
            onClicked: settings.browse(parent.key)
        }
    }

    component Tab: Item {
        id: tabItem
        property string label: ""
        property int page: 0
        readonly property bool current: root.tab === page

        implicitWidth: tabText.implicitWidth + 32
        implicitHeight: 40

        Text {
            id: tabText
            anchors.centerIn: parent
            text: tabItem.label
            color: tabItem.current ? Theme.primary : tabMouse.containsMouse ? Theme.textMain : Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeMd
            font.weight: tabItem.current ? Font.Medium : Font.Normal
        }
        Rectangle {
            visible: tabItem.current
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 2
            color: Theme.primary
        }
        MouseArea {
            id: tabMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            Accessible.role: Accessible.PageTab
            Accessible.name: tabItem.label
            onClicked: root.tab = tabItem.page
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ErrorBanner {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.topMargin: 8
            visible: typeof settings.errorMessage === "string" && settings.errorMessage.length > 0
            text: visible ? settings.errorMessage : ""
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 41
            color: "transparent"

            Row {
                x: 8
                Tab { label: "General"; page: 0 }
                Tab { label: "Sorting"; page: 1 }
                Repeater {
                    model: settings.sections
                    delegate: Tab {
                        required property var modelData
                        required property int index
                        label: modelData.title
                        page: index + 2
                    }
                }
            }
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: Theme.border
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.tab

            ScrollView {
                id: generalScroll
                clip: true
                // Reserve the scrollbar band and position the bar explicitly:
                // a ScrollView never places a ScrollBar supplied as
                // ScrollBar.vertical.
                contentWidth: availableWidth - Theme.scrollbarWidth
                contentHeight: generalColumn.implicitHeight + 32
                ScrollBar.vertical: PxScrollBar {
                    x: generalScroll.mirrored ? 0 : generalScroll.width - width
                    y: generalScroll.topPadding
                    height: generalScroll.availableHeight
                }
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                ColumnLayout {
                    id: generalColumn
                    width: generalScroll.availableWidth - 32
                    x: 16
                    y: 16
                    spacing: 12

                    Group {
                        title: "Folders"
                        PathRow { id: game; label: "Game folder"; key: "game"; text: root.initial.game }
                        PathRow { id: local; label: "Local mods folder"; key: "local"; text: root.initial.local }
                        PathRow { id: workshop; label: "Workshop mods folder"; key: "workshop"; text: root.initial.workshop }
                        PathRow { id: configFolder; label: "Config folder"; key: "config"; text: root.initial.config }
                        PxButton {
                            text: "Auto-detect"
                            onClicked: settings.autoDetect()
                        }
                    }

                    Group {
                        title: "Launch"
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            FormLabel { text: "Arguments" }
                            PxTextField {
                                id: launchArgs
                                Layout.fillWidth: true
                                monospace: true
                                text: root.initial.launchArgs
                                placeholderText: "e.g. -popupwindow -logfile"
                                Accessible.name: "Game launch arguments"
                            }
                        }
                        FormHint { text: "Passed to the game. With the Steam strategy they go through steam://run." }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            FormLabel { text: "Wrapper" }
                            PxTextField {
                                id: launchWrapper
                                Layout.fillWidth: true
                                monospace: true
                                text: root.initial.launchWrapper
                                placeholderText: "e.g. gamemoderun %command%"
                                Accessible.name: "Launch wrapper command"
                            }
                        }
                        FormHint { text: "Direct launch only. Leading KEY=VALUE tokens set environment variables; %command% marks where the game goes, otherwise the wrapper is a prefix." }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            FormLabel { text: "After launch" }
                            PxComboBox {
                                id: afterLaunch
                                Layout.preferredWidth: 220
                                Accessible.name: "Window behaviour after launch"
                                textRole: "text"
                                valueRole: "value"
                                model: [
                                    { text: "Keep PxModRim open", value: 0 },
                                    { text: "Minimize while the game runs", value: 1 },
                                    { text: "Close PxModRim", value: 2 }
                                ]
                                Component.onCompleted: currentIndex = Math.max(0, indexOfValue(root.initial.afterLaunch))
                            }
                        }
                        PxCheckBox {
                            id: confirmErrors
                            text: "Confirm launch when the mod list has errors"
                            checked: root.initial.confirmErrors
                        }
                        PxCheckBox {
                            id: confirmUnsaved
                            text: "Confirm launch when the mod list is unsaved"
                            checked: root.initial.confirmUnsaved
                        }
                        PxCheckBox {
                            id: confirmRunning
                            text: "Confirm launch when the game is already running"
                            checked: root.initial.confirmRunning
                        }
                    }

                    Group {
                        title: "Appearance"
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            FormLabel { text: "Interface scale" }
                            PxComboBox {
                                id: uiScale
                                objectName: "interfaceScale"
                                Layout.preferredWidth: 120
                                Accessible.name: "Interface scale"
                                textRole: "text"
                                valueRole: "value"
                                model: {
                                    const scales = [100, 125, 150, 175, 200, 225, 250]
                                    if (scales.indexOf(root.initial.uiScale) < 0)
                                        scales.push(root.initial.uiScale)
                                    scales.sort((a, b) => a - b)
                                    return scales.map(value => ({ text: value + "%", value: value }))
                                }
                                Component.onCompleted: currentIndex = indexOfValue(root.initial.uiScale)
                            }
                        }
                        FormHint { text: settings.scaleOverrideNote || "Takes effect after restart." }
                        PxCheckBox {
                            id: compact
                            text: "Compact mod list"
                            checked: root.initial.compact
                        }
                    }
                }
            }

            ScrollView {
                id: sortingScroll
                clip: true
                contentWidth: availableWidth - Theme.scrollbarWidth
                contentHeight: sortingColumn.implicitHeight + 32
                ScrollBar.vertical: PxScrollBar {
                    x: sortingScroll.mirrored ? 0 : sortingScroll.width - width
                    y: sortingScroll.topPadding
                    height: sortingScroll.availableHeight
                }
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                ColumnLayout {
                    id: sortingColumn
                    width: sortingScroll.availableWidth - 32
                    x: 16
                    y: 16
                    spacing: 12

                    Group {
                        title: "Sorting options"
                        PxCheckBox {
                            id: useAltIds
                            text: "Use alternative package IDs"
                            checked: root.initial.useAltIds
                        }
                        PxCheckBox {
                            id: checkMissing
                            text: "Check missing dependencies"
                            checked: root.initial.checkMissing
                        }
                        PxCheckBox {
                            id: useCommunity
                            text: "Use community rules database"
                            checked: root.initial.useCommunity
                        }
                        PxCheckBox {
                            id: skipSortPreview
                            text: "Skip Auto-Sort diff preview"
                            checked: root.initial.skipSortPreview === true
                        }
                    }

                    Group {
                        title: "Community rules database"
                        Text {
                            Layout.fillWidth: true
                            text: settings.communityStatus
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeMd
                        }
                        PxProgressBar {
                            Layout.fillWidth: true
                            visible: settings.communityBusy
                                     && typeof settings.communityProgress === "number"
                            from: 0
                            to: Math.max(settings.communityProgressTotal || 100, 1)
                            value: settings.communityProgress || 0
                            indeterminate: !settings.communityProgressTotal
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: settings.communityBusy
                                     && typeof settings.communityProgressText === "string"
                                     && settings.communityProgressText.length > 0
                            text: visible ? settings.communityProgressText : ""
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                        }
                        PxButton {
                            text: "Download or update"
                            enabled: !settings.communityBusy
                            onClicked: settings.downloadCommunityRules()
                        }
                    }

                    Group {
                        title: "Startup impact cache"
                        Text {
                            Layout.fillWidth: true
                            text: settings.cacheStatus
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeMd
                        }
                        PxButton {
                            text: "Clear cache"
                            enabled: settings.cacheAvailable && !settings.cacheBusy
                            onClicked: settings.clearCache()
                        }
                    }
                }
            }

            Repeater {
                model: settings.sections
                delegate: ScrollView {
                    id: sectionScroll
                    required property var modelData
                    clip: true
                    contentWidth: availableWidth - Theme.scrollbarWidth
                    contentHeight: sectionColumn.implicitHeight + 32
                    ScrollBar.vertical: PxScrollBar {
                        x: sectionScroll.mirrored ? 0 : sectionScroll.width - width
                        y: sectionScroll.topPadding
                        height: sectionScroll.availableHeight
                    }
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        id: sectionColumn
                        width: sectionScroll.availableWidth - 32
                        x: 16
                        y: 16
                        spacing: 12

                        Group {
                            title: sectionScroll.modelData.title
                            Loader {
                                Layout.fillWidth: true
                                Component.onCompleted: setSource(sectionScroll.modelData.source, { section: sectionScroll.modelData.section })
                            }
                        }
                    }
                }
            }
        }

        PxDialogFooter {
            Layout.fillWidth: true
            PxButton {
                text: "Cancel"
                onClicked: settings.cancel()
            }
            PxButton {
                objectName: "settingsSave"
                text: "Save"
                variant: "primary"
                onClicked: settings.save(root.values())
            }
        }
    }
}
