import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// About modal. Reads `aboutController` (AboutController) for the version,
// credits and environment; the credits open in their own nested dialog so
// links stay reachable through the controller's scheme check.
PxDialog {
    id: root

    objectName: "aboutDialog"
    width: Math.min(720, parent ? parent.width - 48 : 720)
    height: Math.min(760, parent ? parent.height - 48 : 760)
    title: "About PxModRim"
    closePolicy: Popup.CloseOnEscape

    property var controller: typeof aboutController !== "undefined" ? aboutController : null

    readonly property string appVersion: controller ? controller.appVersion : ""
    readonly property var environmentRows: controller ? controller.environmentRows : []

    contentItem: ColumnLayout {
        spacing: 16

        // Header, story and environment rows scroll as one block: on a short
        // window the story keeps its natural height instead of being clipped
        // to zero, and everything stays reachable.
        ScrollView {
            id: aboutScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            // availableWidth spans the scrollbar band; reserve it.
            contentWidth: availableWidth - Theme.scrollbarWidth
            ScrollBar.vertical: PxScrollBar {}
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: aboutScroll.availableWidth - Theme.scrollbarWidth
                spacing: 16

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 18

                    Image {
                        Layout.alignment: Qt.AlignTop
                        // The SVG's intrinsic size is far wider than the mark;
                        // pin the slot so the header still fits a narrow dialog.
                        Layout.preferredWidth: 88
                        Layout.maximumWidth: 88
                        Layout.preferredHeight: 88
                        Layout.maximumHeight: 88
                        sourceSize.width: 88
                        sourceSize.height: 88
                        source: Theme.logoSource
                        fillMode: Image.PreserveAspectFit
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Text {
                                objectName: "aboutTitle"
                                Layout.minimumWidth: 0
                                text: "PxModRim"
                                color: Theme.textMain
                                font.family: Theme.fontFamily
                                font.pixelSize: 24
                                font.weight: Font.Bold
                            }

                            PxBadge {
                                objectName: "aboutVersionBadge"
                                visible: root.appVersion.length > 0
                                text: "v" + root.appVersion
                                compact: true
                            }

                            Item { Layout.fillWidth: true }
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: "A friendly, modern mod manager for RimWorld."
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeMd
                            wrapMode: Text.Wrap
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: "Scan, sort, resolve dependencies, and manage large mod lists easily."
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeSm
                            wrapMode: Text.Wrap
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        text: "THE PROJECT"
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                        font.capitalization: Font.AllUppercase
                    }

                    Text {
                        id: storyText
                        objectName: "aboutStory"
                        Layout.fillWidth: true
                        textFormat: Text.RichText
                        text: "I used RimPy and RimSort for a long time myself, but with recent "
                              + "updates it kept getting slower and worse — some features even "
                              + "broke my game 🙁<br><br>"
                              + "I initially started working on a PR to fix most of the "
                              + "parallelism issues in RimSort, but realized it didn't make much "
                              + "sense. So I decided to try creating my own alternative with the "
                              + "help of AI. The result is what you see on your screen.<br><br>"
                              + "This is all just my personal opinion based on my experience with "
                              + "RimSort at the time, and things may have changed for the better "
                              + "since then (I hope so!).<br><br><b>— PyXiion</b>"
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeMd
                        wrapMode: Text.WordWrap
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.border
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: root.environmentRows

                        delegate: RowLayout {
                            required property var modelData

                            Layout.fillWidth: true
                            spacing: 14

                            Text {
                                Layout.preferredWidth: 108
                                Layout.alignment: Qt.AlignTop
                                text: modelData.label
                                color: Theme.textDim
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeXs
                                font.weight: Font.DemiBold
                                font.letterSpacing: 0.4
                            }

                            Text {
                                Layout.fillWidth: true
                                text: modelData.value
                                color: Theme.textMain
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeSm
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
            }
        }

        // The utility actions wrap here instead of overflowing the 56px footer
        // at narrow or short widths; the footer keeps only Close.
        Flow {
            Layout.fillWidth: true
            spacing: 8

            PxButton {
                objectName: "aboutProject"
                text: "GitHub"
                variant: "ghost"
                onClicked: if (root.controller) root.controller.openProjectPage()
            }

            PxButton {
                objectName: "aboutReportIssue"
                text: "Report issue"
                variant: "ghost"
                onClicked: if (root.controller) root.controller.openReportIssue()
            }

            PxButton {
                objectName: "aboutCopySystemInfo"
                text: "Copy system info"
                variant: "ghost"
                onClicked: if (root.controller) root.controller.copySystemInfo()
            }

            PxButton {
                objectName: "aboutUploadLogs"
                text: "Upload log & system info…"
                variant: "ghost"
                onClicked: if (root.controller) root.controller.openUploadLogs()
            }

            PxButton {
                objectName: "aboutCredits"
                text: "Open-source credits"
                variant: "ghost"
                onClicked: credits.open()
            }
        }

        Text {
            Layout.fillWidth: true
            text: "PxModRim is an unofficial fan-made tool. RimWorld is a trademark of Ludeon Studios."
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            wrapMode: Text.Wrap
        }
    }

    footer: PxDialogFooter {
        PxButton {
            objectName: "aboutClose"
            text: "Close"
            variant: "primary"
            onClicked: root.reject()
        }
    }

    PxDialog {
        id: credits

        objectName: "creditsDialog"
        width: Math.min(600, root.width - 32)
        height: Math.min(560, root.height - 32)
        title: "Open-Source Credits"
        closePolicy: Popup.CloseOnEscape

        contentItem: Flickable {
            id: creditsFlick
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: creditsText.implicitHeight
            ScrollBar.vertical: PxScrollBar {}

            Text {
                id: creditsText
                objectName: "creditsBrowser"
                width: creditsFlick.width - Theme.scrollbarWidth
                textFormat: Text.RichText
                text: root.controller ? root.controller.creditsHtml : ""
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                wrapMode: Text.WordWrap
                linkColor: Theme.primary
                onLinkActivated: link => {
                    if (root.controller)
                        root.controller.openLink(link)
                }

                HoverHandler {
                    cursorShape: parent.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
                }
            }
        }

        footer: PxDialogFooter {
            PxButton {
                objectName: "creditsClose"
                text: "Close"
                variant: "primary"
                onClicked: credits.reject()
            }
        }
    }
}
