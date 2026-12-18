import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Reusable confirmation modal: severity icon, message with detail, an optional
// "Don't ask again" checkbox and up to three configurable actions. Configure it
// through openPrompt(object); Escape and window closes report rejected().
PxDialog {
    id: root

    objectName: "confirmDialog"

    width: 440
    closePolicy: Popup.CloseOnEscape

    // True when the checkbox was ticked on the accept action. Named apart from
    // Dialog.accepted so the inherited signal keeps meaning "popup accepted".
    signal confirmed(bool dontAskAgain)
    // The optional third action (extraText) was chosen.
    signal extraChosen()

    property string message: ""
    property string detail: ""
    property string acceptText: "OK"
    property string rejectText: "Cancel"
    property string extraText: ""
    // PxButton variant of the accept action: "primary", "dangerSolid", …
    property string variant: "primary"
    property bool showDontAskAgain: false
    property bool dontAskAgain: false
    // Overrides the icon derived from `variant`.
    property string iconName: ""

    // A prompt is resolving when it is set, so the closing popup cannot report
    // rejected() after an explicit choice.
    property bool settled: false

    readonly property string effectiveIcon: {
        if (iconName.length > 0)
            return iconName
        if (variant === "danger" || variant === "dangerSolid")
            return "error"
        if (variant === "warning")
            return "warning"
        return "info"
    }
    readonly property color severityColor: variant === "danger" || variant === "dangerSolid"
        ? Theme.danger
        : variant === "warning" ? Theme.warning : Theme.primary
    readonly property color severityBackground: variant === "danger" || variant === "dangerSolid"
        ? Theme.dangerBg
        : variant === "warning" ? Theme.warningBg : Theme.primaryBg

    function openPrompt(options) {
        const prompt = options || {}
        title = prompt.title || ""
        message = prompt.message || ""
        detail = prompt.detail || ""
        acceptText = prompt.acceptText || "OK"
        rejectText = prompt.rejectText === undefined ? "Cancel" : prompt.rejectText
        extraText = prompt.extraText || ""
        variant = prompt.variant || "primary"
        showDontAskAgain = prompt.showDontAskAgain === true
        dontAskAgain = prompt.dontAskAgain === true
        iconName = prompt.iconName || ""
        settled = false
        open()
        acceptButton.forceActiveFocus()
    }

    function confirm() {
        if (settled)
            return
        settled = true
        const checked = showDontAskAgain && dontAskAgain
        close()
        root.confirmed(checked)
    }

    function chooseExtra() {
        if (settled || extraText.length === 0)
            return
        settled = true
        close()
        root.extraChosen()
    }

    onOpened: settled = false
    onAccepted: settled = true
    // Dialog.reject() (Escape, programmatic reject) already reported the
    // rejection through the inherited signal.
    onRejected: settled = true
    onClosed: {
        if (!settled) {
            settled = true
            root.rejected()
        }
    }

    contentItem: ColumnLayout {
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                Layout.alignment: Qt.AlignTop
                implicitWidth: 36
                implicitHeight: 36
                radius: 18
                color: root.severityBackground

                Image {
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    sourceSize.width: 20
                    sourceSize.height: 20
                    source: "image://icons/" + root.effectiveIcon
                            + "?color=" + encodeURIComponent(root.severityColor)
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    objectName: "confirmDialogMessage"
                    Layout.fillWidth: true
                    text: root.message
                    color: Theme.textMain
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeMd
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "confirmDialogDetail"
                    Layout.fillWidth: true
                    visible: root.detail.length > 0
                    text: root.detail
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                    wrapMode: Text.Wrap
                }
            }
        }

        PxCheckBox {
            id: dontAskBox
            objectName: "confirmDialogDontAsk"
            Layout.leftMargin: 48
            visible: root.showDontAskAgain
            text: "Don't ask again"
            onToggled: root.dontAskAgain = checked
        }

        // A Binding, not `checked:`, so reopening a prompt re-asserts the fresh
        // value after the user clicked the box in an earlier prompt.
        Binding {
            target: dontAskBox
            property: "checked"
            value: root.dontAskAgain
            restoreMode: Binding.RestoreNone
        }
    }

    footer: PxDialogFooter {
        // Extra/Reject sit left of the footer's own expanding spacer.
        hasLeadingSpacer: false

        PxButton {
            objectName: "confirmDialogExtra"
            visible: root.extraText.length > 0
            text: root.extraText
            variant: "ghost"
            onClicked: root.chooseExtra()
        }

        Item { Layout.fillWidth: true }

        PxButton {
            objectName: "confirmDialogReject"
            visible: root.rejectText.length > 0
            text: root.rejectText
            variant: "ghost"
            onClicked: root.reject()
        }

        PxButton {
            id: acceptButton
            objectName: "confirmDialogAccept"
            text: root.acceptText
            variant: root.variant
            onClicked: root.confirm()
        }
    }
}
