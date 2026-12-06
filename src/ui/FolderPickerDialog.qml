import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Destination folder picker for moving mods and folders. The list is already
// flattened by the caller: `rows` holds {id, name, depth, disabled}. Folders
// that may not be a target stay visible but cannot be chosen; double-click or
// Enter on a valid row confirms.
PxDialog {
    id: root

    objectName: "folderPickerDialog"
    width: Math.min(440, parent ? parent.width - 48 : 440)
    height: Math.min(520, parent ? parent.height - 48 : 520)
    closePolicy: Popup.CloseOnEscape

    // The chosen destination id.
    signal folderChosen(double folderId)

    property var rows: []
    property string caption: "Destination folder"
    property double selectedId: -1
    property bool hasSelection: false

    readonly property int selectedIndex: {
        for (let i = 0; i < rows.length; ++i)
            if (hasSelection && rows[i].id === selectedId)
                return i
        return -1
    }
    readonly property bool canConfirm: hasSelection
                                        && selectedIndex >= 0
                                        && !rows[selectedIndex].disabled

    function openFor(folders, captionText) {
        rows = folders || []
        caption = captionText || "Destination folder"
        selectedId = -1
        hasSelection = false
        open()
        Qt.callLater(function() {
            if (rowList.count > 0)
                rowList.forceActiveFocus()
        })
    }

    function selectRow(index) {
        if (index < 0 || index >= rows.length)
            return
        selectedId = rows[index].id
        hasSelection = true
    }

    function moveSelection(step) {
        if (rows.length === 0)
            return
        const index = selectedIndex < 0
                    ? (step > 0 ? 0 : rows.length - 1)
                    : selectedIndex + step
        if (index >= 0 && index < rows.length)
            selectRow(index)
    }

    function confirm() {
        if (!canConfirm)
            return
        accept()
        root.folderChosen(selectedId)
    }

    contentItem: ColumnLayout {
        spacing: 10

        Text {
            Layout.fillWidth: true
            text: root.caption
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
        }

        ScrollView {
            id: pickerScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            // availableWidth spans the scrollbar band; reserve it so the bar
            // never covers folder names.
            contentWidth: availableWidth - Theme.scrollbarWidth
            // A ScrollView never positions a bar supplied to ScrollBar.vertical
            // (only the style's own bar carries geometry), so place it here.
            ScrollBar.vertical: PxScrollBar {
                x: pickerScroll.mirrored ? 0 : pickerScroll.width - width
                y: pickerScroll.topPadding
                height: pickerScroll.availableHeight
            }
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ListView {
                id: rowList
                objectName: "folderPickerList"
                model: root.rows
                currentIndex: root.selectedIndex
                boundsBehavior: Flickable.StopAtBounds
                focus: true
                activeFocusOnTab: true

                Keys.onUpPressed: root.moveSelection(-1)
                Keys.onDownPressed: root.moveSelection(1)
                Keys.onReturnPressed: root.confirm()
                Keys.onEnterPressed: root.confirm()

                delegate: Rectangle {
                    id: rowItem

                    required property int index
                    required property var modelData

                    readonly property bool selected: root.hasSelection
                                                     && root.selectedId === modelData.id

                    width: rowList.width
                    implicitHeight: 32
                    radius: Theme.radiusSm
                    color: selected ? Qt.alpha(Theme.primary, 0.16)
                         : rowMouse.containsMouse && !modelData.disabled ? Theme.elevate3
                         : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8 + (rowItem.modelData.depth || 0) * 18
                        anchors.rightMargin: 8
                        spacing: 8

                        Image {
                            width: 14
                            height: 14
                            sourceSize.width: 14
                            sourceSize.height: 14
                            source: "image://icons/folder?color="
                                    + encodeURIComponent(rowItem.modelData.disabled
                                                         ? Theme.textDim
                                                         : rowItem.selected ? Theme.primary
                                                                            : Theme.textMuted)
                        }

                        Text {
                            Layout.fillWidth: true
                            text: rowItem.modelData.name
                            color: rowItem.modelData.disabled ? Theme.textDim
                                 : rowItem.selected ? Theme.textMain : Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeMd
                            elide: Text.ElideRight
                        }
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !rowItem.modelData.disabled
                        cursorShape: rowItem.modelData.disabled ? Qt.ArrowCursor : Qt.PointingHandCursor
                        onClicked: {
                            rowList.forceActiveFocus()
                            root.selectRow(rowItem.index)
                        }
                        onDoubleClicked: {
                            root.selectRow(rowItem.index)
                            root.confirm()
                        }
                    }

                    Accessible.role: Accessible.ListItem
                    Accessible.name: modelData.name
                    Accessible.selected: selected
                    Accessible.onPressAction: {
                        if (!modelData.disabled) {
                            root.selectRow(rowItem.index)
                            root.confirm()
                        }
                    }
                }

                EmptyState {
                    anchors.centerIn: parent
                    width: parent.width - 32
                    visible: root.rows.length === 0
                    iconName: "folder"
                    title: "No folders yet"
                    detail: "Create a folder first, then move mods into it."
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: root.hasSelection && !root.canConfirm
            text: "That folder can't be a destination here."
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            wrapMode: Text.Wrap
        }
    }

    footer: PxDialogFooter {
        PxButton {
            objectName: "folderPickerCancel"
            text: "Cancel"
            variant: "ghost"
            onClicked: root.reject()
        }

        PxButton {
            objectName: "folderPickerMove"
            text: "Move"
            variant: "primary"
            enabled: root.canConfirm
            onClicked: root.confirm()
        }
    }
}
