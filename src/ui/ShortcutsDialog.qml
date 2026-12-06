import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Keyboard shortcut reference. `rows` holds {keys, action, section} objects;
// each new `section` value starts a labelled group.
PxDialog {
    id: root

    objectName: "shortcutsDialog"
    width: Math.min(560, parent ? parent.width - 48 : 560)
    height: Math.min(640, parent ? parent.height - 48 : 640)
    title: "Keyboard Shortcuts"
    closePolicy: Popup.CloseOnEscape

    property var rows: []

    readonly property var visibleRows: (rows || []).filter(row => row && row.keys)

    function sectionTitle(index) {
        const row = visibleRows[index]
        if (!row || !row.section)
            return ""
        const previous = index > 0 ? visibleRows[index - 1] : null
        return previous && previous.section === row.section ? "" : row.section
    }

    contentItem: ColumnLayout {
        spacing: 4

        ScrollView {
            id: shortcutsScroll
            objectName: "shortcutsDialogScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            // availableWidth spans the scrollbar band; reserve it so the bar
            // never covers shortcut rows.
            contentWidth: availableWidth - Theme.scrollbarWidth
            // A ScrollView never positions a bar supplied to ScrollBar.vertical
            // (only the style's own bar carries geometry), so place it here.
            ScrollBar.vertical: PxScrollBar {
                x: shortcutsScroll.mirrored ? 0 : shortcutsScroll.width - width
                y: shortcutsScroll.topPadding
                height: shortcutsScroll.availableHeight
            }
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: parent.width
                spacing: 4

                Repeater {
                    model: root.visibleRows

                    delegate: ColumnLayout {
                        id: rowItem

                        required property int index
                        required property var modelData

                        readonly property string section: root.sectionTitle(index)

                        Layout.fillWidth: true
                        Layout.topMargin: section.length > 0 ? 14 : 0
                        spacing: 6

                        Text {
                            Layout.fillWidth: true
                            visible: rowItem.section.length > 0
                            text: rowItem.section
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                            font.weight: Font.DemiBold
                            font.letterSpacing: 0.6
                            font.capitalization: Font.AllUppercase
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Rectangle {
                                Layout.preferredWidth: 168
                                implicitHeight: 26
                                radius: Theme.radiusSm
                                color: Theme.elevate0
                                border.width: 1
                                border.color: Theme.border

                                Text {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    text: rowItem.modelData.keys
                                    color: Theme.textMain
                                    font.family: Theme.fontMono
                                    font.pixelSize: Theme.fontSizeSm
                                    elide: Text.ElideRight
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: rowItem.modelData.action
                                color: Theme.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeMd
                                elide: Text.ElideRight
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }

                EmptyState {
                    Layout.fillWidth: true
                    Layout.topMargin: 48
                    visible: root.visibleRows.length === 0
                    iconName: "info"
                    title: "No shortcuts registered"
                    detail: "Menu actions have no keyboard shortcut assigned right now."
                }
            }
        }
    }

    footer: PxDialogFooter {
        PxButton {
            objectName: "shortcutsDialogClose"
            text: "Close"
            variant: "primary"
            onClicked: root.reject()
        }
    }
}
