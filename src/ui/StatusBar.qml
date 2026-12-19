import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Persistent bottom status line: mod counts, clickable error/warning filters,
// the filesystem watcher state and the recorded startup impact.
Rectangle {
    id: root

    property var controller: null

    readonly property var counts: controller && controller.statusCounts
                                  ? controller.statusCounts : ({})

    implicitHeight: 28
    color: Theme.elevate1
    clip: true

    function count(key) {
        const value = counts ? counts[key] : 0
        return typeof value === "number" ? value : 0
    }

    RowLayout {
        id: statusLayout
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 14
        clip: true

        Text {
            text: root.count("total") + " mods"
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            textFormat: Text.PlainText
        }

        Text {
            text: root.count("active") + " active"
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            textFormat: Text.PlainText
        }

        // Clickable diagnostic counts; hidden while clean.
        Item {
            id: errorsItem
            visible: root.count("errors") > 0
            implicitWidth: errorsRow.implicitWidth
            implicitHeight: errorsRow.implicitHeight

            Row {
                id: errorsRow
                spacing: 4

                Image {
                    width: 12
                    height: 12
                    y: (parent.height - height) / 2
                    sourceSize.width: 12
                    sourceSize.height: 12
                    source: "image://icons/error?color=" + encodeURIComponent(Theme.danger)
                }

                Text {
                    text: root.count("errors") + " with errors"
                    color: Theme.danger
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                    textFormat: Text.PlainText
                    verticalAlignment: Text.AlignVCenter
                }
            }

            MouseArea {
                id: errorsArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: if (root.controller) root.controller.filterErrors()
            }

            Loader {
                active: errorsArea.containsMouse
                        && !!root.controller
                        && root.controller.diagnosticStatusText.length > 0
                sourceComponent: PxToolTip {
                    parent: errorsArea
                    visible: true
                    text: root.controller.diagnosticStatusText
                }
            }
        }

        Item {
            id: warningsItem
            visible: root.count("warnings") > 0
            implicitWidth: warningsRow.implicitWidth
            implicitHeight: warningsRow.implicitHeight

            Row {
                id: warningsRow
                spacing: 4

                Image {
                    width: 12
                    height: 12
                    y: (parent.height - height) / 2
                    sourceSize.width: 12
                    sourceSize.height: 12
                    source: "image://icons/warning?color=" + encodeURIComponent(Theme.warning)
                }

                Text {
                    text: root.count("warnings") + " with warnings"
                    color: Theme.warning
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                    textFormat: Text.PlainText
                    verticalAlignment: Text.AlignVCenter
                }
            }

            MouseArea {
                id: warningsArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: if (root.controller) root.controller.filterWarnings()
            }

            Loader {
                active: warningsArea.containsMouse
                        && !!root.controller
                        && root.controller.diagnosticStatusText.length > 0
                sourceComponent: PxToolTip {
                    parent: warningsArea
                    visible: true
                    text: root.controller.diagnosticStatusText
                }
            }
        }

        RowLayout {
            id: watcherRow
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 4

            Image {
                width: 12
                height: 12
                sourceSize.width: 12
                sourceSize.height: 12
                source: "image://icons/clock?color=" + encodeURIComponent(Theme.textDim)
            }

            Text {
                id: watcherStatusText
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: root.controller ? root.controller.watcherStatusText : ""
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
                textFormat: Text.PlainText
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }

        Text {
            id: impactText
            text: root.controller ? root.controller.startupImpactText : "Not measured"
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            textFormat: Text.PlainText

            MouseArea {
                id: impactArea
                anchors.fill: parent
                anchors.margins: -4
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: if (root.controller) root.controller.openStartupImpact()
            }

            Loader {
                active: impactArea.containsMouse
                sourceComponent: PxToolTip {
                    parent: impactArea
                    visible: true
                    text: "Open the startup impact breakdown"
                }
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: Theme.border
    }
}
