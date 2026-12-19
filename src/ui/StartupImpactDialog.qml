import QtQuick
import QtQuick.Controls
import PxModRim

// Startup impact breakdown. Hosts TimeAnalytics.qml; assign `sourceData` (the
// map from buildStartupImpact()) before calling openWithData().
PxDialog {
    id: root

    objectName: "startupImpactDialog"
    width: Math.min(980, parent ? parent.width - 48 : 980)
    height: Math.min(760, parent ? parent.height - 48 : 760)
    title: "Startup impact"
    padding: 0
    topPadding: 0
    leftPadding: 1
    rightPadding: 1
    bottomPadding: 0
    closePolicy: Popup.CloseOnEscape

    property var sourceData: null
    property string selectedKey: ""

    readonly property alias analytics: analyticsView

    function openWithData(data, key) {
        // Filters from a previous open must not hide the requested mod.
        analyticsView.resetFilters()
        sourceData = data === undefined ? null : data
        selectedKey = key || ""
        open()
    }

    // Scrolls the embedded breakdown to `key`, e.g. for "Full breakdown" jumps.
    function selectMod(key) {
        analyticsView.openMod(key)
    }

    onOpened: if (root.selectedKey.length > 0)
                  Qt.callLater(analyticsView.openMod, root.selectedKey)

    contentItem: Item {
        id: contentHost
        clip: true

        TimeAnalytics {
            id: analyticsView
            objectName: "startupImpactAnalytics"
            anchors.fill: parent
            sourceData: root.sourceData
        }
    }

    footer: PxDialogFooter {
        PxButton {
            objectName: "startupImpactClose"
            text: "Close"
            variant: "primary"
            onClicked: root.reject()
        }
    }
}
