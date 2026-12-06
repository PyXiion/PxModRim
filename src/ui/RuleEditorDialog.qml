import QtQuick
import QtQuick.Controls
import PxModRim

// Modal host for RuleEditor.qml, which keeps its own draft state, preview and
// footer and talks to `organizerPanel`. This frames it as a PxDialog instead of
// a QQuickWidget inside a QDialog.
PxDialog {
    id: root

    objectName: "ruleEditorDialog"
    width: Math.min(960, parent ? parent.width - 48 : 960)
    height: Math.min(760, parent ? parent.height - 48 : 760)
    title: "Auto-Folder Rules"
    padding: 0
    closePolicy: Popup.CloseOnEscape

    readonly property alias editor: editorView

    function openEditor() {
        editorView.prepareForOpen()
        if (!visible)
            open()
        Qt.callLater(editorView.forceActiveFocus)
    }

    function closeEditor() {
        if (visible)
            close()
    }

    onClosed: editorView.closeEditor()

    // RuleEditor reports a successful save on the organizer panel; that closes
    // the modal in the pure-QML shell, where no QDialog owns the editor.
    Connections {
        target: typeof organizerPanel !== "undefined" ? organizerPanel : null

        function onRulesSaved() { root.closeEditor() }
    }

    // RuleEditor draws its own footer and fills its host, so it is clipped to
    // the dialog's rounded body instead of painting square corners.
    contentItem: Item {
        id: contentHost
        clip: true

        RuleEditor {
            id: editorView
            objectName: "ruleEditorContent"
            anchors.fill: parent
        }
    }
}
