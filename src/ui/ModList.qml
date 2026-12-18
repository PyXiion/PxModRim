import QtQuick
import QtQuick.Controls
import PxModRim

Rectangle {
    id: root
    color: Theme.elevate1
    clip: true

    // Injected by WorkspaceView; the fallbacks keep ModListPanel working until
    // it is retired.
    property var controller: null
    property var listModel: null
    property bool isSplitActivePane: false
    property bool keyboardActive: listView.activeFocus

    readonly property var panel: controller !== null && controller !== undefined
        ? controller
        : (typeof modListPanel !== "undefined" ? modListPanel : null)
    readonly property var proxy: listModel !== null && listModel !== undefined
        ? listModel
        : (typeof modListModel !== "undefined" ? modListModel : null)
    readonly property bool compactMode: Boolean(panel && panel.compactMode)
    // Split mode can leave this pane ~300px wide; the single-line layout keeps
    // names readable there without the user toggling compact mode.
    readonly property bool narrow: width < 380
    readonly property bool compactRows: compactMode || narrow
    readonly property int rowHeight: compactRows ? 32 : 52
    readonly property int rowStride: compactRows ? 34 : 54
    ListView {
        id: listView
        objectName: "listView"
        anchors.fill: parent
        spacing: 2
        model: root.proxy
        delegate: dragDelegate
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: 2000
        focus: true
        currentIndex: -1
        Accessible.role: Accessible.List
        Accessible.name: "Mods"

        reuseItems: true
        cacheBuffer: 100

        property int dragSourceIndex: -1
        property int dragTargetIndex: -1
        property real autoScrollSpeed: 0
        property var selectedIndices: []
        property var selectedUuids: []
        property int anchorIndex: -1
        property string anchorUuid: ""
        property string currentUuid: ""

        ScrollBar.vertical: PxScrollBar {
            active: true
        }
        section.property: "sectionName"
        section.criteria: ViewSection.FullString
        section.delegate: Component {
            Item {
                width: listView.width
                height: section !== "" ? 28 : 0
                visible: section !== ""

                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 16
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    Text {
                        id: sectionLabel
                        text: section
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                        font.weight: Font.Bold
                        font.letterSpacing: 0.5
                        font.capitalization: Font.AllUppercase
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - sectionLabel.width - parent.spacing
                        height: 1
                        color: Theme.border
                    }
                }
            }
        }

        moveDisplaced: Transition {
            NumberAnimation { properties: "y"; duration: 120; easing.type: Easing.InOutQuad }
        }
    }

    // Split mode: mods dragged out of the tree land at the hovered row.
    DropArea {
        id: splitDrop
        objectName: "splitDropArea"
        anchors.fill: parent
        enabled: root.isSplitActivePane
        property int targetRow: -1

        onEntered: (drag) => targetRow = root.insertionRowForY(drag.y)
        onPositionChanged: (drag) => targetRow = root.insertionRowForY(drag.y)
        onExited: targetRow = -1
        onDropped: (drop) => {
            var uuid = drop.getDataAsString("text/plain")
            var row = root.insertionRowForY(drop.y)
            targetRow = -1
            if (uuid && row >= 0 && root.panel)
                root.panel.activateModAt(uuid, row)
            drop.acceptProposedAction()
        }

        Rectangle {
            visible: splitDrop.containsDrag && splitDrop.targetRow >= 0
            x: 0
            y: {
                var rowItem = listView.itemAtIndex(splitDrop.targetRow)
                return rowItem ? rowItem.y - listView.contentY : 0
            }
            width: listView.width
            height: 2
            color: Theme.primary
            z: 998
        }
    }

    EmptyState {
        objectName: "emptyStateText"
        anchors.fill: parent
        visible: listView.count === 0
        iconName: "mods"
        title: "No mods to show"
        Accessible.name: title
    }

    Timer {
        id: autoScrollTimer
        interval: 16
        repeat: true
        running: dragProxy.visible && listView.autoScrollSpeed !== 0
        onTriggered: {
            var newContentY = listView.contentY + listView.autoScrollSpeed
            var maxContentY = Math.max(0, listView.contentHeight - listView.height)
            listView.contentY = Math.max(0, Math.min(maxContentY, newContentY))
            var center = dragProxy.mapToItem(
                listView.contentItem,
                dragProxy.width / 2,
                dragProxy.height / 2
            )
            listView.dragTargetIndex = root.targetIndexForPoint(center.x, center.y)
        }
    }

    Connections {
        target: root.proxy
        function onLayoutChanged() { root.reconcileSelection() }
        function onModelReset() { root.reconcileSelection() }
        function onRowsMoved() { root.reconcileSelection() }
    }

    // ── Drag proxy ──
    Rectangle {
        id: dragProxy
        objectName: "dragProxy"
        visible: false
        width: listView.width
        height: root.rowHeight
        radius: Theme.radiusMd
        color: Theme.elevate3
        opacity: 0.92
        z: 1000

        property int pressOffsetY: 0
        property string modName: ""
        property string modPackageId: ""
        property string providerColor: ""

        Rectangle {
            x: 28; y: 10; width: 32; height: 32
            radius: Theme.radiusSm
            color: dragProxy.providerColor || Theme.elevate3
            Text {
                anchors.centerIn: parent
                text: dragProxy.modName ? dragProxy.modName.charAt(0).toUpperCase() : "?"
                color: Theme.elevate0
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeLg
                font.weight: Font.Bold
            }
        }

        Column {
            x: 68; y: 8
            width: parent.width - 78
            Text {
                width: parent.width
                text: dragProxy.modName
                color: Theme.textMain
                font.family: Theme.fontFamily
                font.bold: true
                font.pixelSize: Theme.fontSizeMd
                elide: Text.ElideRight
                maximumLineCount: 1
            }
            Text {
                width: parent.width
                text: dragProxy.modPackageId
                visible: text !== ""
                color: Theme.textDim
                font.pixelSize: Theme.fontSizeSm
                font.family: Theme.fontMono
                elide: Text.ElideRight
                maximumLineCount: 1
            }
        }
    }

    Rectangle {
        visible: dragProxy.visible && listView.dragTargetIndex >= 0 && (root.proxy ? listView.dragTargetIndex < root.proxy.activeCount : true)
        x: 0
        y: {
            var targetItem = listView.itemAtIndex(listView.dragTargetIndex)
            if (targetItem) {
                return targetItem.y - listView.contentY
            }
            var rowH = root.rowStride
            return Math.max(0, Math.min(
                listView.height - height,
                listView.dragTargetIndex * rowH - listView.contentY
            ))
        }
        width: listView.width
        height: 2
        color: Theme.primary
        z: 999
    }
    // ── Delegate ──
    Component {
        id: dragDelegate

        Rectangle {
            id: delegateRect
            width: listView.width
            height: root.rowHeight
            radius: Theme.radiusMd

            color: {
                var highlighted = false
                if (root.panel) {
                    root.panel.highlightRevision // re-evaluate when highlights change
                    highlighted = root.panel.isHighlighted(model.uuid)
                }
                if (listView.selectedIndices.indexOf(index) >= 0)
                    return highlighted
                        ? Qt.tint(Theme.elevate4, Qt.alpha(Theme.primary, 0.25))
                        : Theme.elevate4
                if (highlighted)
                    return Qt.alpha(Theme.primary, 0.25)
                if (mouseArea.containsMouse && !dragProxy.visible)
                    return Theme.elevate3
                return "transparent"
            }
            opacity: listView.dragSourceIndex === index && dragProxy.visible ? 0.0 : 1.0
            Accessible.role: Accessible.ListItem
            Accessible.name: (model.loadIndex > 0 ? "#" + model.loadIndex + ", " : "")
                + (model.name || "")
                + (model.packageId ? ", " + model.packageId : "")
            Accessible.selected: listView.selectedIndices.indexOf(index) >= 0

            MouseArea {
                objectName: "rowMouseArea"
                id: mouseArea
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: (mouse) => {
                    if (mouse.button === Qt.RightButton) {
                        if (listView.selectedUuids.indexOf(model.uuid) < 0)
                            root.selectRow(index, model.uuid, Qt.NoModifier)
                        root.panel.showContextMenu(listView.selectedUuids)
                        return
                    }
                    root.selectRow(index, model.uuid, mouse.modifiers)
                }
            }

            Item {
                id: dragHandle
                x: 0
                width: 24
                height: parent.height
                visible: model.loadIndex > 0

                Image {
                    anchors.centerIn: parent
                    width: 16
                    height: 16
                    sourceSize.width: 16
                    sourceSize.height: 16
                    opacity: (root.proxy && root.proxy.isFiltered) ? Theme.disabledOpacity : 1.0
                    source: "image://icons/grip?color=" + encodeURIComponent(
                        (root.proxy && root.proxy.isFiltered) ? Theme.textDim : Theme.textMuted)
                }

                Loader {
                    active: Boolean(root.proxy && root.proxy.isFiltered)
                    sourceComponent: PxToolTip {
                        text: "Clear search and filters to reorder"
                        visible: dragArea.containsMouse
                    }
                }

                MouseArea {
                    id: dragArea
                    objectName: "dragArea"
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    cursorShape: (root.proxy && root.proxy.isFiltered)
                        ? Qt.ArrowCursor
                        : (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor)

                    property real pressRootX: 0
                    property real pressRootY: 0

                    onPressed: (mouse) => {
                        root.selectRow(index, model.uuid, mouse.modifiers)
                        if (root.proxy && root.proxy.isFiltered)
                            return
                        var point = dragArea.mapToItem(root, mouse.x, mouse.y)
                        pressRootX = point.x
                        pressRootY = point.y

                        var delegatePosition = delegateRect.mapToItem(root, 0, 0)
                        dragProxy.modName = model.name || ""
                        dragProxy.modPackageId = model.packageId || ""
                        dragProxy.providerColor = model.providerColor || ""
                        dragProxy.pressOffsetY = mouse.y
                        dragProxy.x = delegatePosition.x
                        dragProxy.y = delegatePosition.y
                        listView.dragSourceIndex = index
                        listView.dragTargetIndex = index
                    }

                    onPositionChanged: (mouse) => {
                        if (!pressed)
                            return
                        var point = dragArea.mapToItem(root, mouse.x, mouse.y)
                        if (!dragProxy.visible) {
                            var distance = Math.abs(point.x - pressRootX)
                                + Math.abs(point.y - pressRootY)
                            if (distance < Qt.styleHints.startDragDistance)
                                return
                            dragProxy.visible = true
                        }

                        dragProxy.y = point.y - dragProxy.pressOffsetY
                        var center = dragProxy.mapToItem(
                            listView.contentItem,
                            dragProxy.width / 2,
                            dragProxy.height / 2
                        )
                        listView.dragTargetIndex = root.targetIndexForPoint(center.x, center.y)

                        var edgeThreshold = 40
                        var bottomEdge = listView.height - edgeThreshold
                        if (point.y < edgeThreshold) {
                            var topDistance = edgeThreshold - point.y
                            listView.autoScrollSpeed = -Math.min(
                                15,
                                Math.max(3, topDistance / 2)
                            )
                        } else if (point.y > bottomEdge) {
                            var bottomDistance = point.y - bottomEdge
                            listView.autoScrollSpeed = Math.min(
                                15,
                                Math.max(3, bottomDistance / 2)
                            )
                        } else {
                            listView.autoScrollSpeed = 0
                        }
                    }

                    onReleased: {
                        var sourceIndex = listView.dragSourceIndex
                        var targetIndex = listView.dragTargetIndex
                        var shouldMove = dragProxy.visible && sourceIndex !== targetIndex
                        dragProxy.visible = false
                        listView.autoScrollSpeed = 0
                        listView.dragSourceIndex = -1
                        listView.dragTargetIndex = -1
                        if (shouldMove) {
                            root.panel.moveRow(sourceIndex, targetIndex)
                        }
                    }

                    onCanceled: {
                        dragProxy.visible = false
                        listView.autoScrollSpeed = 0
                        listView.dragSourceIndex = -1
                        listView.dragTargetIndex = -1
                    }
                }
            }

            Item {
                id: loadIndexItem
                x: 24
                width: 32
                height: parent.height

                Text {
                    anchors.centerIn: parent
                    text: model.loadIndex > 0 ? ("#" + model.loadIndex) : "–"
                    color: model.loadIndex > 0 ? Theme.textMuted : Theme.textDim
                    font.pixelSize: Theme.fontSizeSm
                    font.family: Theme.fontMono
                    font.weight: model.loadIndex > 0 ? Font.Medium : Font.Normal
                }
            }

            Item {
                x: 56
                width: 32
                height: parent.height

                PxCheckIndicator {
                    anchors.centerIn: parent
                    checkState: model.checkState
                    hovered: checkboxArea.containsMouse
                }

                MouseArea {
                    id: checkboxArea
                    objectName: "checkboxArea"
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: (
                        model.checkState === Qt.Checked ? "Disable " : "Enable "
                    ) + (model.name || "mod")
                    Accessible.checked: model.checkState === Qt.Checked
                    onClicked: (mouse) => {
                        root.selectRow(index, model.uuid, mouse.modifiers)
                        root.toggleCheckAt(index)
                    }
                    Accessible.onPressAction: {
                        root.selectRow(index, model.uuid, Qt.NoModifier)
                        root.toggleCheckAt(index)
                    }
                }
            }

            // ── Avatar (hidden in compact mode) ──
            Rectangle {
                visible: !root.compactRows
                x: 88; y: 8; width: 36; height: 36
                radius: Theme.radiusSm
                color: model.providerColor || Theme.elevate3

                Text {
                    anchors.centerIn: parent
                    text: model.name ? model.name.charAt(0).toUpperCase() : "?"
                    color: Theme.elevate0
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeLg
                    font.weight: Font.Bold
                }
            }

            // ── Standard 2-line layout (name + packageId) ──
            Column {
                visible: !root.compactRows
                x: 132; y: 8
                width: parent.width - badgesRow.width - 142
                spacing: 1

                Text {
                    width: parent.width
                    text: model.name || ""
                    color: Theme.textMain
                    font.family: Theme.fontFamily
                    font.bold: true
                    font.pixelSize: Theme.fontSizeMd
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Text {
                    width: parent.width
                    text: model.packageId || ""
                    visible: text !== ""
                    color: Theme.textDim
                    font.pixelSize: Theme.fontSizeSm
                    font.family: Theme.fontMono
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }

            // ── Compact single-line layout ──
            Row {
                visible: root.compactRows
                x: 92
                // Badges win the right edge when they fit; the name keeps at
                // least 60px either way.
                width: Math.max(60, parent.width - badgesRow.width - 102)
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                clip: true

                Text {
                    id: compactNameText
                    text: model.name || ""
                    color: Theme.textMain
                    font.family: Theme.fontFamily
                    font.bold: true
                    font.pixelSize: Theme.fontSizeSm
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, parent.width - (compactSubText.visible ? Math.min(compactSubText.implicitWidth + 6, parent.width * 0.45) : 0))
                }

                Text {
                    id: compactSubText
                    text: (model.modVersion ? model.modVersion + " " : "") + (model.packageId ? "(" + model.packageId + ")" : "")
                    visible: text !== "" && (parent.width - compactNameText.width - 6) >= 40
                    width: Math.min(implicitWidth, Math.max(0, parent.width - compactNameText.width - 6))
                    color: Theme.textDim
                    font.pixelSize: Theme.fontSizeXs
                    font.family: Theme.fontMono
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            // ── Badges row (right-aligned) ──
            Row {
                id: badgesRow
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                // Startup impact pill
                Loader {
                    id: startupImpactLoader
                    active: model.startupImpact > 0
                    visible: active
                    anchors.verticalCenter: parent.verticalCenter
                    sourceComponent: PxBadge {
                        compact: root.compactRows
                        text: model.startupImpactText
                        textColor: Theme.onAccent
                        fillColor: model.startupImpactColor
                        tooltip: "Startup impact: adds " + model.startupImpactText + " to game load"
                    }
                }

                PxBadge {
                    visible: !!model.providerLabel && root.width >= 420
                    anchors.verticalCenter: parent.verticalCenter
                    compact: root.compactRows
                    outlined: true
                    text: model.providerLabel || ""
                    accent: model.providerColor || Theme.border
                    textColor: model.providerColor || Theme.textMuted
                }

                PxBadge {
                    visible: !!model.modVersion && root.width >= 520
                    anchors.verticalCenter: parent.verticalCenter
                    compact: root.compactRows
                    text: model.modVersion || ""
                }

                // Error badge
                Loader {
                    active: !!model.hasError
                    visible: active
                    anchors.verticalCenter: parent.verticalCenter
                    sourceComponent: DiagnosticBadge {
                        level: "error"
                        tooltip: model.errorTooltip || ""
                    }
                }

                // Warning badge
                Loader {
                    active: !!model.hasWarning
                    visible: active
                    anchors.verticalCenter: parent.verticalCenter
                    sourceComponent: DiagnosticBadge {
                        level: "warning"
                        tooltip: model.warningTooltip || ""
                    }
                }
            }
        }
    }

    // ── Keyboard navigation ──
    Shortcut {
        sequence: "Up"
        context: Qt.WindowShortcut
        enabled: root.keyboardActive
        onActivated: navigate(false, -1)
    }
    Shortcut {
        sequence: "Down"
        context: Qt.WindowShortcut
        enabled: root.keyboardActive
        onActivated: navigate(false, 1)
    }
    Shortcut {
        sequence: "Shift+Up"
        context: Qt.WindowShortcut
        enabled: root.keyboardActive
        onActivated: navigate(true, -1)
    }
    Shortcut {
        sequence: "Shift+Down"
        context: Qt.WindowShortcut
        enabled: root.keyboardActive
        onActivated: navigate(true, 1)
    }
    Shortcut {
        sequences: ["Return", "Space"]
        context: Qt.WindowShortcut
        enabled: root.keyboardActive
        onActivated: root.toggleCheckedRows(listView.selectedIndices)
    }
    Shortcut {
        sequence: "Ctrl+A"
        context: Qt.WindowShortcut
        enabled: root.keyboardActive
        onActivated: {
            var indices = []
            var uuids = []
            for (var i = 0; i < listView.count; ++i) {
                indices.push(i)
                uuids.push(root.panel.uuidAt(i))
            }
            listView.selectedIndices = indices
            listView.selectedUuids = uuids
            listView.anchorIndex = listView.count - 1
            listView.anchorUuid = uuids.length > 0 ? uuids[uuids.length - 1] : ""
            listView.currentIndex = listView.count - 1
            listView.currentUuid = listView.anchorUuid
            root.publishSelection(listView.currentUuid)
        }
    }

    function selectRange(index) {
        var start = Math.min(listView.anchorIndex, index)
        var end = Math.max(listView.anchorIndex, index)
        var range = []
        var rangeUuids = []
        for (var row = start; row <= end; ++row) {
            range.push(row)
            rangeUuids.push(root.panel.uuidAt(row))
        }
        listView.selectedIndices = range
        listView.selectedUuids = rangeUuids
    }

    function selectRow(index, uuid, modifiers) {
        listView.forceActiveFocus()
        if (modifiers & Qt.ControlModifier) {
            var indices = listView.selectedIndices.slice()
            var uuids = listView.selectedUuids.slice()
            var selectedPosition = uuids.indexOf(uuid)
            if (selectedPosition >= 0) {
                uuids.splice(selectedPosition, 1)
                indices.splice(selectedPosition, 1)
            } else {
                indices.push(index)
                uuids.push(uuid)
            }
            listView.selectedIndices = indices
            listView.selectedUuids = uuids
            listView.anchorIndex = index
            listView.anchorUuid = uuid
        } else if (modifiers & Qt.ShiftModifier && listView.anchorIndex >= 0) {
            selectRange(index)
        } else {
            listView.selectedIndices = [index]
            listView.selectedUuids = [uuid]
            listView.anchorIndex = index
            listView.anchorUuid = uuid
        }

        listView.currentIndex = index
        listView.currentUuid = uuid
        root.publishSelection(uuid)
    }

    // The selected set is shared with the tree and the bulk bar, so hand the
    // controller every selected uuid, not just the clicked one.
    function publishSelection(primary) {
        if (root.controller) {
            root.controller.applySelection(
                listView.selectedUuids, primary || "")
            return
        }
        if (primary)
            root.panel.modSelected(primary)
    }

    // Tree-driven selection arrives through the controller; mirror it into the
    // rows so highlights and the bulk actions agree.
    function syncFromController() {
        if (!root.controller)
            return
        var uuids = root.controller.selectedUuids
        if (!uuids)
            return
        if (uuids.join("\u0000") === listView.selectedUuids.join("\u0000"))
            return
        var indices = []
        for (var i = 0; i < uuids.length; ++i) {
            var row = root.panel.rowForUuid(uuids[i])
            if (row >= 0)
                indices.push(row)
        }
        if (indices.length !== uuids.length)
            return
        listView.selectedUuids = uuids.slice()
        listView.selectedIndices = indices
        var primary = root.controller.selectedUuid
        if (primary) {
            var currentRow = root.panel.rowForUuid(primary)
            if (currentRow >= 0) {
                listView.currentIndex = currentRow
                listView.currentUuid = primary
                listView.anchorIndex = currentRow
                listView.anchorUuid = primary
            }
        }
    }

    Connections {
        target: root.controller
        function onSelectionChanged() { root.syncFromController() }
    }

    function revealRow(index, uuid) {
        selectRow(index, uuid, 0)
        listView.positionViewAtIndex(index, ListView.Center)
    }

    function navigate(extend, direction) {
        var newIndex = listView.currentIndex + direction
        if (newIndex < 0 || newIndex >= listView.count)
            return

        var uuid = root.panel.uuidAt(newIndex)
        if (extend) {
            if (listView.anchorIndex < 0) {
                listView.anchorIndex = newIndex
                listView.anchorUuid = uuid
            }
            selectRange(newIndex)
        } else {
            listView.selectedIndices = [newIndex]
            listView.selectedUuids = [uuid]
            listView.anchorIndex = newIndex
            listView.anchorUuid = uuid
        }

        listView.currentIndex = newIndex
        listView.currentUuid = uuid
        listView.positionViewAtIndex(newIndex, ListView.Contain)
        root.publishSelection(uuid)
    }

    function reconcileSelection() {
        var indices = []
        var uuids = []
        for (var i = 0; i < listView.selectedUuids.length; ++i) {
            var uuid = listView.selectedUuids[i]
            var row = root.panel.rowForUuid(uuid)
            if (row >= 0) {
                indices.push(row)
                uuids.push(uuid)
            }
        }
        listView.selectedIndices = indices
        listView.selectedUuids = uuids

        var currentRow = listView.currentUuid ? root.panel.rowForUuid(listView.currentUuid) : -1
        if (currentRow < 0 && indices.length > 0) {
            currentRow = indices[0]
            listView.currentUuid = uuids[0]
            root.publishSelection(listView.currentUuid)
        } else if (currentRow < 0) {
            // No primary row here. Selection is shared with the tree and the
            // details pane, so an empty list never clears it.
            listView.currentIndex = -1
            listView.currentUuid = ""
            listView.anchorIndex = -1
            listView.anchorUuid = ""
            return
        }
        listView.currentIndex = currentRow

        var anchorRow = listView.anchorUuid ? root.panel.rowForUuid(listView.anchorUuid) : -1
        if (anchorRow < 0) {
            anchorRow = currentRow
            listView.anchorUuid = listView.currentUuid
        }
        listView.anchorIndex = anchorRow
    }

    // Row a dropped mod should occupy: before the hovered row when the pointer
    // is in its upper half, after it otherwise.
    // Row checkboxes and keyboard toggles: the injected workspace controller
    // takes proxy rows, the legacy panel takes an int row.
    function toggleCheckAt(index) {
        if (root.controller)
            root.controller.toggleRow(index)
        else
            root.panel.toggleCheck(index)
    }

    function toggleCheckedRows(rows) {
        if (root.controller)
            root.controller.toggleChecked(rows)
        else
            root.panel.toggleChecked(rows)
    }

    function insertionRowForY(y) {
        if (!root.proxy || root.proxy.activeCount <= 0)
            return -1
        var contentY = y + listView.contentY
        var row = listView.indexAt(listView.width / 2, contentY)
        if (row < 0)
            return contentY <= 0 ? 0 : Math.min(root.proxy.activeCount, listView.count)
        var rowItem = listView.itemAtIndex(row)
        var past = rowItem ? contentY > rowItem.y + rowItem.height / 2 : false
        return Math.max(0, Math.min(row + (past ? 1 : 0), root.proxy.activeCount))
    }

    function targetIndexForPoint(x, y) {
        if (listView.count === 0 || !root.proxy || root.proxy.activeCount <= 0)
            return -1
        var maxActiveTarget = root.proxy.activeCount - 1
        var idx = listView.indexAt(x, y)
        if (idx >= 0)
            return Math.max(0, Math.min(idx, maxActiveTarget))
        if (y <= 0)
            return 0
        if (y >= listView.contentHeight)
            return maxActiveTarget
        idx = listView.indexAt(x, y + 16)
        if (idx >= 0)
            return Math.max(0, Math.min(idx, maxActiveTarget))
        idx = listView.indexAt(x, y - 16)
        if (idx >= 0)
            return Math.max(0, Math.min(idx, maxActiveTarget))
        var rowH = root.rowStride
        return Math.max(0, Math.min(Math.floor(y / rowH), maxActiveTarget))
    }
}
