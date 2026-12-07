import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

Rectangle {
    id: root
    color: Theme.elevate1
    clip: true

    property string anchorKey: ""
    property string focusedKey: ""
    property int dropRow: -1
    property var dropTarget: null
    property var tagEditor: null

    // Injected by WorkspaceView; the fallbacks keep OrganizerViewPanel working
    // until it is retired.
    property var controller: null
    property var treeModel: null
    readonly property var panel: controller !== null && controller !== undefined
        ? controller
        : (typeof organizerPanel !== "undefined" ? organizerPanel : null)
    readonly property var treeSource: treeModel !== null && treeModel !== undefined
        ? treeModel
        : (typeof modTreeModel !== "undefined" ? modTreeModel : null)
    // Split mode: dragging a mod out of the tree hands it to the active-order
    // pane instead of dropping on a folder.
    readonly property bool externalDrag: controller !== null && controller !== undefined
        && controller.viewMode === "split"

    function openTags() {
        if (controller !== null && controller !== undefined) {
            controller.openTags()
            return
        }
        if (!tagEditor)
            tagEditor = tagEditorComponent.createObject(root)
        if (tagEditor)
            tagEditor.open()
    }

    function expandAll() {
        tree.expandRecursively()
        panel.persistAllCollapsed(false)
    }

    function collapseAll() {
        tree.collapseRecursively()
        root.anchorKey = ""
        root.focusedKey = ""
        panel.persistAllCollapsed(true)
    }

    function restoreExpansion() {
        var indexes = panel.expandedIndexes()
        for (var i = 0; i < indexes.length; ++i) {
            var row = tree.rowAtIndex(indexes[i])
            if (row >= 0 && !tree.isExpanded(row))
                tree.expand(row)
        }
    }

    function clickRow(index, row, modifiers) {
        var range = []
        var key = root.treeSource.data(index, Qt.UserRole + 2)
        var anchorRow = tree.rowAtIndex(root.treeSource.indexForKey(root.anchorKey))
        if ((modifiers & Qt.ShiftModifier) && anchorRow >= 0) {
            var from = Math.min(anchorRow, row)
            var to = Math.max(anchorRow, row)
            for (var r = from; r <= to; ++r)
                range.push(tree.index(r, 0))
        } else {
            root.anchorKey = key
        }
        root.focusedKey = key
        panel.selectRow(index, modifiers, range)
        tree.forceActiveFocus()
    }

    function toggleRow(index, row) {
        var collapsed = tree.isExpanded(row)
        if (collapsed)
            tree.collapse(row)
        else
            tree.expand(row)
        panel.persistCollapsed(index, collapsed)
        if (!collapsed)
            root.restoreExpansion()
    }

    function navigateRow(row, modifiers) {
        if (row < 0 || row >= tree.rows)
            return
        clickRow(tree.index(row, 0), row, modifiers)
        tree.positionViewAtRow(row, TableView.Contain)
    }

    function activeRow() {
        var row = tree.rowAtIndex(root.treeSource.indexForKey(root.focusedKey))
        if (row < 0)
            root.focusedKey = ""
        return row
    }

    property int modelRevision: 0
    readonly property bool noModsInstalled: {
        modelRevision
        if (tree.rows !== 1)
            return false
        var idx = tree.index(0, 0)
        return root.treeSource.data(idx, Qt.UserRole + 1) === "ungrouped"
            && root.treeSource.data(idx, Qt.UserRole + 7) === 0
    }

    function selectAll() {
        if (tree.rows === 0)
            return
        var all = []
        for (var r = 0; r < tree.rows; ++r)
            all.push(tree.index(r, 0))
        panel.selectRow(all[0], Qt.NoModifier, [])
        panel.selectRow(all[all.length - 1], Qt.ShiftModifier, all)
        root.anchorKey = root.treeSource.data(all[0], Qt.UserRole + 2)
        root.focusedKey = root.treeSource.data(all[all.length - 1], Qt.UserRole + 2)
    }

    Component.onCompleted: Qt.callLater(root.restoreExpansion)

    Connections {
        target: root.treeSource
        function onDataChanged() { root.modelRevision++ }
        function onRowsInserted() { root.modelRevision++ }
        function onRowsRemoved() { root.modelRevision++ }
        function onModelReset() {
            root.modelRevision++
            root.anchorKey = ""
            Qt.callLater(root.restoreExpansion)
            root.focusedKey = ""
        }
    }

    TreeView {
        id: tree
        objectName: "organizerTreeView"
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        clip: true
        model: root.treeSource
        columnWidthProvider: function() { return tree.width }
        onWidthChanged: forceLayout()
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: false
        focus: true
        ScrollBar.vertical: PxScrollBar {}
        Keys.onPressed: function(event) {
            var row = root.activeRow()
            if (event.key === Qt.Key_Down || event.key === Qt.Key_Up) {
                root.navigateRow(row < 0 ? 0 : row + (event.key === Qt.Key_Down ? 1 : -1), event.modifiers)
                event.accepted = true
            } else if (event.key === Qt.Key_Right && row >= 0) {
                if (!tree.isExpanded(row))
                    root.toggleRow(tree.index(row, 0), row)
                event.accepted = true
            } else if (event.key === Qt.Key_Left && row >= 0) {
                if (tree.isExpanded(row)) {
                    root.toggleRow(tree.index(row, 0), row)
                } else {
                    var depth = tree.depth(row)
                    for (var parentRow = row - 1; parentRow >= 0; --parentRow) {
                        if (tree.depth(parentRow) < depth) {
                            root.navigateRow(parentRow, Qt.NoModifier)
                            break
                        }
                    }
                }
                event.accepted = true
            } else if (event.key === Qt.Key_Space && row >= 0) {
                panel.toggleCheck(tree.index(row, 0))
                event.accepted = true
            } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && row >= 0) {
                var enterIndex = tree.index(row, 0)
                if (tree.hasChildren(row))
                    root.toggleRow(enterIndex, row)
                else
                    panel.toggleCheck(enterIndex)
                event.accepted = true
            } else if (event.key === Qt.Key_A && (event.modifiers & Qt.ControlModifier)) {
                root.selectAll()
                event.accepted = true
            }
        }

        delegate: Rectangle {
            id: item
            required property int row
            required property int column
            required property int depth
            required property bool expanded
            required property bool hasChildren
            required property var model

            implicitWidth: tree.width
            implicitHeight: item.model.kind === "mod" ? 30 : 32
            radius: Theme.radiusSm
            color: root.dropRow === item.row || item.model.selected
                ? Theme.primaryBg
                : rowMouse.containsMouse ? Theme.elevate3 : "transparent"
            border.width: root.dropRow === item.row ? 1 : 0
            border.color: Theme.primary
            Accessible.role: Accessible.TreeItem
            Accessible.name: item.model.name || ""
            Accessible.selected: !!item.model.selected

            Repeater {
                model: item.depth
                delegate: Rectangle {
                    required property int index
                    x: 12 + index * 20
                    width: 1
                    height: item.height
                    color: Theme.border
                }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 4 + item.depth * 20
                anchors.rightMargin: 10
                spacing: 7
                Item {
                    Layout.preferredWidth: 18
                    Layout.preferredHeight: 28
                    Image {
                        anchors.centerIn: parent
                        visible: item.hasChildren
                        source: "image://icons/chevron?color=" + encodeURIComponent(Theme.textDim)
                        sourceSize.width: 13
                        sourceSize.height: 13
                        rotation: item.expanded ? 90 : 0
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: item.hasChildren
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.toggleRow(tree.index(item.row, 0), item.row)
                    }
                }

                Item {
                    Layout.preferredWidth: 20
                    Layout.preferredHeight: 28
                    PxCheckIndicator {
                        anchors.centerIn: parent
                        checkState: item.model.checkState
                        hovered: checkMouse.containsMouse
                    }
                    MouseArea {
                        id: checkMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        Accessible.role: Accessible.CheckBox
                        Accessible.name: (item.model.checkState === Qt.Checked ? "Disable " : "Enable ") + item.model.name
                        Accessible.checked: item.model.checkState === Qt.Checked
                        onClicked: panel.toggleCheck(tree.index(item.row, 0))
                        Accessible.onPressAction: panel.toggleCheck(tree.index(item.row, 0))
                    }
                }

                Image {
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                    source: "image://icons/"
                            + (item.model.kind === "mod" ? (item.model.providerIcon || "folder") : "folder")
                            + "?color=" + encodeURIComponent(
                                item.model.kind === "mod" ? (item.model.providerColor || Theme.textDim)
                                : item.model.kind === "ungrouped" ? Theme.textDim : Theme.primary)
                    sourceSize.width: 16
                    sourceSize.height: 16
                    fillMode: Image.PreserveAspectFit
                }

                Text {
                    text: item.model.name || ""
                    Layout.fillWidth: true
                    Layout.minimumWidth: 48
                    color: item.model.kind === "ungrouped" || (item.model.kind === "mod" && item.model.checkState !== Qt.Checked)
                           ? Theme.textMuted : Theme.textMain
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeMd
                    font.bold: item.model.kind !== "mod"
                    font.italic: item.model.kind === "ungrouped"
                    elide: Text.ElideRight
                }

                PxBadge {
                    visible: item.model.kind === "mod" && item.model.loadIndex > 0
                    text: "#" + item.model.loadIndex
                    textColor: Theme.textMuted
                    fillColor: Theme.elevate4
                }

                PxBadge {
                    visible: !!item.model.hasRule
                    text: "Auto"
                    textColor: Theme.warning
                    fillColor: Theme.warningBg
                }

                PxBadge {
                    // Narrow panes (split at 900px) keep the name readable.
                    visible: item.model.kind === "mod" && !!item.model.providerLabel
                             && item.width >= 320
                    outlined: true
                    text: item.model.providerLabel || ""
                    accent: item.model.providerColor || Theme.border
                    textColor: item.model.providerColor || Theme.textMuted
                }

                PxBadge {
                    visible: item.model.kind === "mod" && !!item.model.modVersion
                             && item.width >= 430
                    text: item.model.modVersion || ""
                }

                Repeater {
                    model: item.model.kind === "mod" ? (item.model.tags || []) : []
                    delegate: PxBadge {
                        required property var modelData
                        property color tagColor: modelData.color
                        text: modelData.name
                        textColor: tagColor
                        fillColor: Qt.rgba(tagColor.r, tagColor.g, tagColor.b, 0.14)
                    }
                }

                DiagnosticBadge {
                    visible: !!item.model.hasError
                    level: "error"
                    tooltip: item.model.errorTooltip || ""
                }

                DiagnosticBadge {
                    visible: !!item.model.hasWarning
                    level: "warning"
                    tooltip: item.model.warningTooltip || ""
                }

                PxBadge {
                    visible: item.model.kind !== "mod"
                    textColor: Theme.textMuted
                    fillColor: Theme.elevate3
                    text: item.model.filtering
                          ? item.model.visibleCount + " of " + item.model.totalCount
                          : item.model.enabledCount + "/" + item.model.totalCount
                }
            }

            // External drag source for split mode: the pane on the right
            // receives the uuid and inserts the mod at the hovered row.
            Item {
                id: treeDragItem
                anchors.fill: parent
                visible: false
                Drag.active: false
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.MoveAction
                Drag.proposedAction: Qt.MoveAction
            }

            MouseArea {
                id: rowMouse
                anchors.fill: parent
                z: -1
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                hoverEnabled: true
                preventStealing: true
                property real pressX: 0
                property real pressY: 0
                property bool dragging: false
                property bool pendingSingle: false
                onPressed: function(mouse) {
                    pressX = mouse.x
                    pressY = mouse.y
                    dragging = false
                    pendingSingle = false
                    if (mouse.button === Qt.RightButton) {
                        panel.contextMenu(tree.index(item.row, 0))
                        return
                    }
                    if (mouse.modifiers === Qt.NoModifier && item.model.selected)
                        pendingSingle = true
                    else
                        root.clickRow(tree.index(item.row, 0), item.row, mouse.modifiers)
                }
                onPositionChanged: function(mouse) {
                    if (!(pressedButtons & Qt.LeftButton))
                        return
                    if (!dragging && Math.abs(mouse.x - pressX) + Math.abs(mouse.y - pressY) < Qt.styleHints.startDragDistance)
                        return
                    dragging = true
                    var pos = rowMouse.mapToItem(tree.contentItem, mouse.x, mouse.y)
                    var cell = tree.cellAtPosition(Qt.point(pos.x, pos.y))
                    var target = cell.y >= 0 ? tree.index(cell.y, 0) : null
                    root.dropTarget = target !== null && panel.canDrop(tree.index(item.row, 0), target) ? target : null
                    root.dropRow = root.dropTarget !== null ? cell.y : -1
                    if (root.externalDrag && item.model.kind === "mod") {
                        treeDragItem.Drag.mimeData = { "text/plain": item.model.uuid }
                        treeDragItem.Drag.hotSpot.x = 12
                        treeDragItem.Drag.hotSpot.y = item.height / 2
                        treeDragItem.Drag.startDrag()
                    }
                }
                onReleased: function(mouse) {
                    if (dragging && root.dropTarget !== null)
                        panel.dropOn(tree.index(item.row, 0), root.dropTarget)
                    else if (!dragging && pendingSingle)
                        root.clickRow(tree.index(item.row, 0), item.row, Qt.NoModifier)
                    dragging = false
                    pendingSingle = false
                    root.dropTarget = null
                    root.dropRow = -1
                }
                onCanceled: {
                    dragging = false
                    pendingSingle = false
                    root.dropTarget = null
                    root.dropRow = -1
                }
                onDoubleClicked: {
                    if (item.model.kind !== "mod")
                        root.toggleRow(tree.index(item.row, 0), item.row)
                }
            }
        }
    }

    Component {
        id: tagEditorComponent
        TagEditor {
            tagRows: panel ? panel.tagRows : []
            selectedCount: panel ? panel.selectedTagCount : 0
            errorMessage: panel ? panel.editorError : ""
            onCreateRequested: (name, color) => panel.createTag(name, color)
            onUpdateRequested: (id, name, color) => panel.updateTag(id, name, color)
            onDeleteRequested: id => panel.deleteTag(id)
            onAssignmentRequested: (id, add) => panel.assignTag(id, add)
        }
    }


    Connections {
        target: panel
        function onTagCreated() {
            if (root.tagEditor)
                root.tagEditor.clearInputs()
        }
    }

    EmptyState {
        anchors.centerIn: parent
        width: parent.width - 48
        visible: panel && (!panel.ready || tree.rows === 0 || root.noModsInstalled)
        iconName: panel && panel.ready ? "empty" : ""
        title: !panel || !panel.ready ? "Loading organizer…"
               : root.noModsInstalled ? "No mods installed"
               : "No mods match this filter"
        detail: panel && panel.ready && !root.noModsInstalled
                ? "Try a different filter or search." : ""
    }
}
