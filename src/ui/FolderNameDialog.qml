import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Organizer folder name prompt, for creating and renaming folders. The confirm
// action is labelled with `verb` and disabled while the name is blank.
PxDialog {
    id: root

    objectName: "folderNameDialog"
    width: Math.min(400, parent ? parent.width - 48 : 400)
    closePolicy: Popup.CloseOnEscape

    // Emitted with the trimmed name when the user confirms.
    signal nameAccepted(string name)

    property string initialName: ""
    property string verb: "Create"
    property string fieldLabel: "Folder name"
    property bool submitting: false

    readonly property string trimmedName: nameInput.text.trim()
    readonly property bool nameValid: trimmedName.length > 0

    function openFor(name, actionLabel, label) {
        initialName = name || ""
        verb = actionLabel || "Create"
        fieldLabel = label || "Folder name"
        submitting = false
        // The field's `text: root.initialName` binding is what fills it, but an
        // edit in an earlier prompt wrote the text property directly and broke
        // that binding, so assign it explicitly on every open.
        nameInput.text = initialName
        open()
        nameInput.forceActiveFocus()
        nameInput.selectAll()
    }

    function submit() {
        if (!nameValid || submitting)
            return
        submitting = true
        const name = trimmedName
        accept()
        root.nameAccepted(name)
    }

    contentItem: ColumnLayout {
        spacing: 10

        Text {
            Layout.fillWidth: true
            text: root.fieldLabel
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
        }

        PxTextField {
            id: nameInput
            objectName: "folderNameInput"
            Layout.fillWidth: true
            placeholderText: "e.g. Quality of life"
            onAccepted: root.submit()
            Keys.onReturnPressed: root.submit()
            Keys.onEnterPressed: root.submit()
        }
    }

    footer: PxDialogFooter {
        PxButton {
            objectName: "folderNameCancel"
            text: "Cancel"
            variant: "ghost"
            onClicked: root.reject()
        }

        PxButton {
            objectName: "folderNameConfirm"
            text: root.verb
            variant: "primary"
            enabled: root.nameValid
            onClicked: root.submit()
        }
    }
}
