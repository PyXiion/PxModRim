import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// App update offer: version, release notes and the Skip/Later/Download choice.
// Download opens the release page through `openUrl` (http/https only).
PxDialog {
    id: root

    objectName: "updateDialog"
    width: Math.min(600, parent ? parent.width - 48 : 600)
    height: Math.min(560, parent ? parent.height - 48 : 560)
    title: "Update Available"
    closePolicy: Popup.CloseOnEscape

    // Skip records `releaseTag` as skipped and closes.
    signal skipped()
    // The user chose to download; `url` is the release page.
    signal downloadRequested(string url)

    property string releaseTag: ""
    property string currentVersion: ""
    property string notes: ""
    property string releaseUrl: ""
    property bool notesAreMarkdown: true

    readonly property bool hasNotes: notes.trim().length > 0

    function isWebUrl(text) {
        const colon = text.indexOf(":")
        return colon > 0
                && (text.slice(0, colon).toLowerCase() === "http"
                    || text.slice(0, colon).toLowerCase() === "https")
    }

    function acceptDownload() {
        if (isWebUrl(releaseUrl))
            root.downloadRequested(releaseUrl)
        root.accept()
    }

    contentItem: ColumnLayout {
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                implicitWidth: 36
                implicitHeight: 36
                radius: 18
                color: Theme.successBg

                Image {
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    sourceSize.width: 20
                    sourceSize.height: 20
                    source: "image://icons/download?color=" + encodeURIComponent(Theme.success)
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Text {
                    objectName: "updateDialogVersion"
                    Layout.fillWidth: true
                    text: root.releaseTag.length > 0
                          ? "PxModRim " + root.releaseTag + " is available"
                          : "A new PxModRim release is available"
                    color: Theme.textMain
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeLg
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }

                Text {
                    Layout.fillWidth: true
                    visible: root.currentVersion.length > 0
                    text: "You are running " + root.currentVersion + "."
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.border
        }

        ScrollView {
            id: notesScroll
            objectName: "updateDialogNotes"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            // availableWidth still spans the scrollbar band; reserve it so the
            // bar never covers release-notes text.
            contentWidth: availableWidth - Theme.scrollbarWidth
            // A ScrollView never positions a bar supplied to ScrollBar.vertical
            // (only the style's own bar carries geometry), so place it here.
            ScrollBar.vertical: PxScrollBar {
                x: notesScroll.mirrored ? 0 : notesScroll.width - width
                y: notesScroll.topPadding
                height: notesScroll.availableHeight
            }
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            Text {
                width: parent.width
                textFormat: root.notesAreMarkdown ? Text.MarkdownText : Text.PlainText
                text: root.hasNotes ? root.notes : "No release notes."
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeMd
                wrapMode: Text.Wrap
                linkColor: Theme.primary
                onLinkActivated: link => {
                    if (root.isWebUrl(link))
                        Qt.openUrlExternally(link)
                }

                HoverHandler {
                    cursorShape: parent.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: "Downloading the release yourself is the safest way to update; automatic updates may come later."
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            wrapMode: Text.Wrap
        }
    }

    footer: PxDialogFooter {
        // Skip is left-aligned before the footer's own expanding spacer.
        hasLeadingSpacer: false

        PxButton {
            objectName: "updateDialogSkip"
            text: "Skip This Version"
            variant: "ghost"
            onClicked: {
                root.skipped()
                root.reject()
            }
        }

        Item { Layout.fillWidth: true }

        PxButton {
            objectName: "updateDialogLater"
            text: "Later"
            variant: "ghost"
            onClicked: root.reject()
        }

        PxButton {
            objectName: "updateDialogDownload"
            text: "Download"
            variant: "primary"
            onClicked: root.acceptDownload()
        }
    }
}
