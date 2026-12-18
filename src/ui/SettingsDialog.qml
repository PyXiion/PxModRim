import QtQuick
import QtQuick.Controls
import PxModRim

// Modal host for Settings.qml. The form keeps its own Save/Cancel footer and
// talks to the `settings` context object (SettingsController), so this shell
// only supplies the dialog chrome and closes on save or cancel.
PxDialog {
    id: root

    objectName: "settingsDialog"
    property var controller: null
    property int openGeneration: 0

    width: Math.min(760, parent ? parent.width - 48 : 760)
    height: Math.min(640, parent ? parent.height - 48 : 640)
    padding: 0
    topPadding: 0
    leftPadding: 0
    rightPadding: 0
    bottomPadding: 0
    header: null
    footer: null
    closePolicy: Popup.CloseOnEscape

    onOpened: {
        ++openGeneration
        if (root.controller)
            root.controller.reload()
        settingsLoader.active = false
        settingsLoader.setSource(Qt.resolvedUrl("Settings.qml"))
        settingsLoader.active = true
    }
    onClosed: {
        // The Save/Cancel button that closed the dialog is still on the JS
        // stack; destroying Settings.qml synchronously would delete the
        // handler's own object.
        const generation = root.openGeneration
        Qt.callLater(function() {
            if (generation === root.openGeneration)
                settingsLoader.active = false
        })
    }

    contentItem: Item {
        clip: true

        // Unloaded on close, so the next open starts from fresh fields instead
        // of the previous session's edits.
        Loader {
            id: settingsLoader
            objectName: "settingsLoader"
            anchors.fill: parent
        }
    }

    Connections {
        target: root.controller
        ignoreUnknownSignals: true

        function onCancelRequested() {
            root.reject()
        }
    }
}
