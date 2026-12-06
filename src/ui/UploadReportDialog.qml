import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Diagnostic report upload. The confirm/upload/failed states of the old
// UploadConfirmDialog + UploadFailedDialog live here; `uploadController`
// (UploadReportController) does the building and uploading and emits
// saveToFileRequested() so the shell can show a native save dialog.
PxDialog {
    id: root

    objectName: "uploadReportDialog"
    width: Math.min(600, parent ? parent.width - 48 : 600)
    height: Math.min(560, parent ? parent.height - 48 : 560)
    title: "Upload Log & System Info"
    closePolicy: Popup.CloseOnEscape

    property var controller: typeof uploadController !== "undefined" ? uploadController : null

    readonly property bool busy: controller ? controller.busy : false
    readonly property string errorMessage: controller ? controller.errorMessage : ""
    readonly property string url: controller ? controller.url : ""
    readonly property bool failed: errorMessage.length > 0

    function reset() {
        if (controller)
            controller.clearResult()
    }

    onClosed: root.reset()
    Component.onDestruction: root.reset()

    contentItem: ColumnLayout {
        spacing: 12

        Text {
            Layout.fillWidth: true
            visible: !root.busy && root.url.length === 0
            text: "This action generates and uploads an anonymized diagnostic report to help diagnose issues."
            color: Theme.textMain
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeMd
            wrapMode: Text.Wrap
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.busy && root.url.length === 0
            spacing: 6

            Text {
                Layout.fillWidth: true
                text: "The report includes:"
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
            }

            Repeater {
                model: [
                    "Recent application log contents (last ~2 MB)",
                    "System details (OS, architecture, Qt)",
                    "RimWorld version and configured directory paths",
                    "Mod collection count and active mod list in load order"
                ]

                delegate: Text {
                    required property string modelData
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    text: "•  " + modelData
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                    wrapMode: Text.Wrap
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 8
                text: "Privacy & security:"
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
            }

            Repeater {
                model: [
                    "Your home directory path is replaced with '~'",
                    "Your username in other user-directory paths is replaced with '<user>'"
                ]

                delegate: Text {
                    required property string modelData
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    text: "•  " + modelData
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                    wrapMode: Text.Wrap
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 8
                text: "Notice: the uploaded report will be publicly viewable by anyone with the link."
                color: Theme.warning
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                wrapMode: Text.Wrap
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.busy
            spacing: 10

            Item { Layout.fillHeight: true }

            PxProgressBar {
                Layout.fillWidth: true
                indeterminate: true
            }

            Text {
                Layout.fillWidth: true
                text: "Building and uploading the report…"
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeMd
                horizontalAlignment: Text.AlignHCenter
            }

            Item { Layout.fillHeight: true }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.busy && root.url.length > 0
            spacing: 10

            Item { Layout.fillHeight: true }

            Image {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                sourceSize.width: 32
                sourceSize.height: 32
                source: "image://icons/check-circle?color=" + encodeURIComponent(Theme.success)
            }

            Text {
                objectName: "uploadReportSuccess"
                Layout.fillWidth: true
                text: "Report uploaded. The link is on your clipboard."
                color: Theme.textMain
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeMd
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }

            PxTextField {
                objectName: "uploadReportUrl"
                Layout.fillWidth: true
                readOnly: true
                text: root.url
            }

            Item { Layout.fillHeight: true }
        }

        ErrorBanner {
            objectName: "uploadReportError"
            Layout.fillWidth: true
            text: root.failed
                  ? "Couldn't upload the report:\n" + root.errorMessage
                    + "\n\nYou can save it to a file instead."
                  : ""
        }
    }

    footer: PxDialogFooter {
        // Save/Copy is left-aligned before the footer's own expanding spacer.
        hasLeadingSpacer: false

        PxButton {
            objectName: "uploadReportSave"
            visible: root.url.length === 0
            text: root.failed ? "Save to file…" : "Save to file instead…"
            variant: "ghost"
            enabled: !root.busy
            onClicked: if (root.controller) root.controller.requestSaveToFile()
        }

        PxButton {
            objectName: "uploadReportCopy"
            visible: root.url.length > 0
            text: "Copy link"
            variant: "ghost"
            onClicked: if (root.controller) root.controller.copyUrl()
        }

        Item { Layout.fillWidth: true }

        PxButton {
            objectName: "uploadReportClose"
            text: root.url.length > 0 || root.failed ? "Close" : "Cancel"
            variant: "ghost"
            onClicked: root.reject()
        }

        PxButton {
            objectName: "uploadReportUpload"
            visible: root.url.length === 0
            text: root.failed ? "Retry upload" : "Upload"
            variant: "primary"
            enabled: !root.busy
            onClicked: if (root.controller) root.controller.upload()
        }
    }
}
