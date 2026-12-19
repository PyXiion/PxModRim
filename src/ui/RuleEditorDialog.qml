import QtQuick
import QtQuick.Controls
import PxModRim

// Modal host for RuleEditor.qml. The editor keeps its own draft state, preview
// and organizer-panel calls; this dialog provides the frame (rounded corners,
// border, footer buttons) and maps the editor's actions onto accept/reject.
PxDialog {
    id: root

    objectName: "ruleEditorDialog"
    width: Math.min(960, parent ? parent.width - 48 : 960)
    height: Math.min(760, parent ? parent.height - 48 : 760)
    title: "Auto-Folder Rules"
    padding: 0
    topPadding: 0
    leftPadding: 1
    rightPadding: 1
    bottomPadding: 1
    closePolicy: Popup.CloseOnEscape

    // Injected by WorkspaceView; the fallback keeps the QWidget-hosted editor
    // working until OrganizerViewPanel is retired.
    property var controller: null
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

    // Escape and the footer's Cancel both reject: close the dialog and leave
    // the saved rules untouched.
    onRejected: editorView.closeEditor()

    contentItem: Item {
        id: contentHost
        clip: true

        RuleEditor {
            id: editorView
            objectName: "ruleEditorContent"
            anchors.fill: parent
            embedded: true
            controller: root.controller
            onCancelRequested: root.reject()
        }
    }

    footer: PxDialogFooter {
        PxButton {
            objectName: "organizerCancelRules"
            text: "Cancel"
            variant: "ghost"
            onClicked: root.reject()
        }

        PxButton {
            objectName: "organizerSaveRules"
            text: "Save"
            variant: "primary"
            onClicked: root.editor.submitRules()
        }
    }

    // The organizer panel reports a successful save; that is the dialog's
    // accept, in both the pure-QML shell and the QWidget-hosted editor.
    Connections {
        target: root.controller !== null && root.controller !== undefined
            ? root.controller
            : (typeof organizerPanel !== "undefined" ? organizerPanel : null)

        function onRulesSaved() { root.accept() }
    }
}
