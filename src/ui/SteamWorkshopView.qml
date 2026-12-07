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
    readonly property bool shouldLoad: Boolean(root.viewController
                                               && root.viewController.hasWebEngine)

    DownloadSidebar {
        Layout.preferredWidth: 240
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
            objectName: "steamWorkshopLoader"
            anchors.fill: parent
            active: root.shouldLoad

            // setSource with initial properties assigns viewController before
            // SteamWorkshop.qml's Component.onCompleted calls preload().
            // Decision uses shouldLoad, not active: the active binding may not
            // have re-evaluated yet when the change handler runs.
            function syncSource() {
                if (!root.shouldLoad) {
                    setSource("")
                    return
                }
                if (item && item.viewController === root.viewController)
                    return
                setSource(Qt.resolvedUrl("SteamWorkshop.qml"),
                          { viewController: root.viewController })
            }
        }

        EmptyState {
            anchors.fill: parent
            visible: !loader.active
            title: "Steam Workshop browser unavailable"
            detail: "This build does not include the Steam Workshop web browser."
        }
    }

    Component.onCompleted: loader.syncSource()
    onViewControllerChanged: loader.syncSource()
    onShouldLoadChanged: loader.syncSource()
}
