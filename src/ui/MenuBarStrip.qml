import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Alt-toggled inline menu bar. AppController owns the visibility flag; the
// window shows this strip between the top edge and the header.
Rectangle {
    id: root

    property var controller: null

    implicitHeight: 26
    color: Theme.elevate0

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 6
        anchors.rightMargin: 6
        spacing: 2

        component BarButton: PxButton {
            id: barButton
            variant: "ghost"
            implicitHeight: 24
            leftPadding: 10
            rightPadding: 10
            font.pixelSize: Theme.fontSizeSm
            property var menu: null
            onClicked: if (menu) menu.popup(barButton, 0, barButton.height)
        }

        BarButton {
            id: fileButton
            text: "File"
            menu: fileMenu
        }

        BarButton {
            id: viewButton
            text: "View"
            menu: viewMenu
        }

        BarButton {
            id: modsButton
            text: "Mods"
            menu: modsMenu
        }

        BarButton {
            id: helpButton
            text: "Help"
            menu: helpMenu
        }

        Item { Layout.fillWidth: true }
    }

    PxMenu {
        id: fileMenu

        PxMenuItem {
            text: "Save mod list"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.save()
        }
        PxMenuItem {
            text: "Settings…"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.openSettings()
        }
        MenuSeparator {}
        PxMenuItem {
            text: "Quit"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.requestClose()
        }
    }

    PxMenu {
        id: viewMenu

        PxMenuItem {
            text: "Focus search"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.focusSearch()
        }
        MenuSeparator {}
        PxMenuItem {
            text: "Next view"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.nextView()
        }
        PxMenuItem {
            text: "Previous view"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.previousView()
        }
        MenuSeparator {}
        PxMenuItem {
            text: "Toggle fullscreen"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.toggleFullscreen()
        }
    }

    PxMenu {
        id: modsMenu

        PxMenuItem {
            text: "Refresh mods"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.refresh()
        }
        PxMenuItem {
            text: "Full mod rescan"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.fullRescan()
        }
        MenuSeparator {}
        PxMenuItem {
            text: "Auto-sort mods"
            enabled: root.controller !== null
            onTriggered: if (root.controller) root.controller.autoSort()
        }
        PxMenuItem {
            text: "Update downloaded mods"
            enabled: root.controller !== null && root.controller.downloadsAvailable
            onTriggered: if (root.controller) root.controller.updateMods()
        }
    }

    PxMenu {
        id: helpMenu

        PxMenuItem {
            text: "Report Issue"
            onTriggered: if (root.controller) root.controller.reportIssue()
        }
        PxMenuItem {
            text: "Log & System Info…"
            onTriggered: if (root.controller) root.controller.openUploadReport()
        }
        PxMenuItem {
            text: "Open Logs Folder"
            onTriggered: if (root.controller) root.controller.openLogs()
        }
        MenuSeparator {}
        PxMenuItem {
            text: "Keyboard Shortcuts"
            onTriggered: if (root.controller) root.controller.openShortcuts()
        }
        PxMenuItem {
            text: "Check for Updates…"
            onTriggered: if (root.controller) root.controller.checkUpdatesForUser()
        }
        MenuSeparator {}
        PxMenuItem {
            text: "About PxModRim"
            onTriggered: if (root.controller) root.controller.openAbout()
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.border
    }
}
