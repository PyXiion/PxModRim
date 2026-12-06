import QtQuick
import QtQuick.Layouts
import PxModRim

// The Steam Workshop browser without WebEngine: DownloadSidebar.qml and the
// WebEngine-free fallback stay loadable in every build, while SteamWorkshop.qml
// (the only file importing QtWebEngine) is pulled in at runtime when available.
RowLayout {
    id: root
    spacing: 0

    property var viewController: null

    DownloadSidebar {
        Layout.preferredWidth: 260
        Layout.fillHeight: true
        viewController: root.viewController
        downloadEnabled: root.viewController
                         ? root.viewController.downloadEnabled : true
    }

    Rectangle {
        Layout.preferredWidth: 1
        Layout.fillHeight: true
        color: Theme.border
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        Loader {
            id: loader
            anchors.fill: parent
            active: Boolean(root.viewController
                            && root.viewController.hasWebEngine)
            source: active ? Qt.resolvedUrl("SteamWorkshop.qml") : ""
            onLoaded: if (item)
                          item.viewController = root.viewController
        }

        EmptyState {
            anchors.fill: parent
            visible: !loader.active
            title: "Steam Workshop browser unavailable"
            detail: "This build does not include the Steam Workshop web browser."
        }
    }
}
