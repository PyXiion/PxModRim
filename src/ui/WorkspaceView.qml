import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Unified workspace: filters, a Tree/Order/Split view over the same mods, and
// the mod details pane. Everything is driven by `viewController`
// (WorkspaceController) from PxModRim; no Qt Widgets are involved.
Rectangle {
    id: root
    color: Theme.elevate1

    property var viewController: null
    readonly property var controller: viewController
    readonly property string mode: controller ? controller.viewMode : "order"
    readonly property bool organizerAvailable: controller ? controller.organizerAvailable : false
    readonly property bool organizing: organizerAvailable && mode !== "order"
    // Narrow windows keep the work area: the details pane tucks into its strip
    // below this width and can still be opened with one click.
    readonly property bool infoNarrow: root.width < 880
    // The bulk bar keeps every action reachable but drops labels when the
    // center pane is too narrow for them.
    readonly property bool compactBulkBar: centerPane.width < 720
    readonly property bool infoOpen: controller
        ? (!controller.infoCollapsed && !root.infoNarrow) : false

    // ── Folder prompt / picker state ─────────────────
    property string folderNameTitle: ""
    property string folderNameInitial: ""
    property string folderNameVerb: "Create"
    property string folderPickerTitle: "Destination folder"
    property var folderPickerRowsValue: []

    function openFolderName(title, initial, verb) {
        root.folderNameTitle = title
        root.folderNameInitial = initial
        root.folderNameVerb = verb
        folderNameDialog.openFor(initial, verb, "Folder name")
    }

    function openFolderPicker(title) {
        root.folderPickerTitle = title
        root.folderPickerRowsValue = controller ? controller.folderPickerRows() : []
        folderPicker.openFor(root.folderPickerRowsValue, title)
    }

    Shortcut {
        sequence: "Ctrl+F"
        context: Qt.WindowShortcut
        enabled: root.visible
        onActivated: searchField.forceActiveFocus()
    }

    // A stored pane width follows a real handle drag only; transient layout
    // squeezes must not overwrite the user's preference. Both handles share
    // this delegate, so each drag snapshots both panes and the timer saves
    // only the pane whose width actually changed.
    property real dragStartSidebarWidth: 0
    property real dragStartInfoWidth: 0

    Timer {
        id: paneWidthSave
        interval: 220
        onTriggered: {
            if (!root.controller) return
            const sidebarNow = Math.round(sidebar.width)
            const infoNow = Math.round(infoPane.width)
            if (sidebarNow !== Math.round(root.dragStartSidebarWidth))
                root.controller.setSidebarWidth(sidebarNow)
            if (root.infoOpen &&
                    infoNow !== Math.round(root.dragStartInfoWidth))
                root.controller.setInfoWidth(infoNow)
        }
    }

    // ── Panes ────────────────────────────────────────
    SplitView {
        id: mainSplit
        anchors.fill: parent
        orientation: Qt.Horizontal
        // SplitView instantiates this delegate for every handle; the one that
        // ends a drag restarts the debounced save.
        handle: Rectangle {
            implicitHeight: mainSplit.height
            implicitWidth: 4
            color: SplitHandle.hovered || SplitHandle.pressed ? Theme.primary : Theme.border

            readonly property bool splitPressed: SplitHandle.pressed
            onSplitPressedChanged: {
                if (splitPressed) {
                    root.dragStartSidebarWidth = sidebar.width
                    root.dragStartInfoWidth = infoPane.width
                } else if (root.controller) {
                    paneWidthSave.restart()
                }
            }
        }

        FilterSidebar {
            id: sidebar
            objectName: "workspaceSidebar"
            SplitView.preferredWidth: root.controller ? root.controller.sidebarWidth : 240
            SplitView.minimumWidth: 120
            SplitView.maximumWidth: 420
            model: root.controller ? root.controller.filterModel : null
            currentIndex: root.controller ? root.controller.sidebarIndex : 0
            onActivated: (index) => {
                if (root.controller)
                    root.controller.selectSidebarFilter(index)
            }
        }

        // ── Center ───────────────────────────────────
        Rectangle {
            id: centerPane
            objectName: "workspaceCenter"
            SplitView.fillWidth: true
            SplitView.minimumWidth: 340
            color: Theme.elevate1

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                // First-run banner.
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: firstRun.implicitHeight + 20
                    visible: root.controller && !root.controller.hasGamePath
                    color: Theme.warningBg

                    RowLayout {
                        id: firstRun
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            text: "Game folder not configured. Set it before mods can load."
                            color: Theme.textMain
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeMd
                            wrapMode: Text.WordWrap
                        }
                        PxButton {
                            text: "Auto-detect Game Path"
                            variant: "secondary"
                            onClicked: if (root.controller) root.controller.autoDetectGamePath()
                        }
                        PxButton {
                            text: "Open Settings"
                            variant: "primary"
                            onClicked: if (root.controller) root.controller.openSettings()
                        }
                    }
                }

                // Toolbar.
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 52
                    color: Theme.elevate2

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: Theme.border
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 8

                        // Search with an inline clear button.
                        Item {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 110
                            Layout.maximumWidth: 380
                            implicitHeight: 32

                            PxTextField {
                                id: searchField
                                objectName: "searchField"
                                anchors.fill: parent
                                placeholderText: "Search mods, package ID, author, tags\u2026"
                                text: root.controller ? root.controller.searchQuery : ""
                                Component.onCompleted: {
                                    if (root.controller)
                                        root.controller.focusSearchRequested.connect(
                                            function() { searchField.forceActiveFocus() })
                                }
                                onTextChanged: {
                                    if (root.controller && root.controller.searchQuery !== text)
                                        debounce.restart()
                                }
                                Timer {
                                    id: debounce
                                    interval: 160
                                    onTriggered: {
                                        if (root.controller)
                                            root.controller.setSearchFilter(searchField.text)
                                    }
                                }
                                Keys.onEscapePressed: {
                                    text = ""
                                    if (root.controller)
                                        root.controller.setSearchFilter("")
                                }
                            }
                            PxButton {
                                anchors.right: parent.right
                                anchors.rightMargin: 2
                                anchors.verticalCenter: parent.verticalCenter
                                implicitWidth: 26
                                implicitHeight: 26
                                variant: "ghost"
                                iconName: "close"
                                visible: searchField.text.length > 0
                                tooltip: "Clear search"
                                onClicked: {
                                    searchField.text = ""
                                    if (root.controller)
                                        root.controller.setSearchFilter("")
                                }
                            }
                        }

                        // Segmented Tree | Order | Split switcher.
                        Rectangle {
                            objectName: "modeSwitcher"
                            implicitHeight: 32
                            implicitWidth: modeRow.implicitWidth + 6
                            radius: Theme.radiusMd
                            color: Theme.elevate0

                            Row {
                                id: modeRow
                                anchors.centerIn: parent
                                spacing: 2

                                Repeater {
                                    model: ["tree", "order", "split"]
                                    delegate: Rectangle {
                                        required property string modelData
                                        readonly property bool active: root.mode === modelData
                                        readonly property bool enabledMode:
                                            modelData === "order" || root.organizerAvailable
                                        readonly property string label:
                                            modelData === "tree" ? "Tree"
                                            : modelData === "order" ? "Order" : "Split"
                                        width: Math.max(52, modeLabel.implicitWidth + 20)
                                        height: 28
                                        radius: Theme.radiusSm - 1
                                        color: active ? Theme.elevate3
                                               : modeMouse.containsMouse && enabledMode
                                                 ? Theme.elevate2 : "transparent"
                                        opacity: enabledMode ? 1 : Theme.disabledOpacity

                                        Text {
                                            id: modeLabel
                                            anchors.centerIn: parent
                                            text: parent.label
                                            color: parent.active ? Theme.primary : Theme.textMuted
                                            font.family: Theme.fontFamily
                                            font.pixelSize: Theme.fontSizeSm
                                            font.weight: parent.active ? Font.DemiBold : Font.Normal
                                        }
                                        MouseArea {
                                            id: modeMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            enabled: parent.enabledMode
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: if (root.controller)
                                                root.controller.setViewMode(parent.modelData)
                                        }
                                    }
                                }
                            }
                        }

                        PxButton {
                            objectName: "compactToggle"
                            iconName: "bars"
                            variant: root.controller && root.controller.compactMode
                                ? "primary" : "ghost"
                            tooltip: "Compact rows"
                            visible: centerPane.width >= 520
                            checkable: false
                            onClicked: if (root.controller)
                                root.controller.setCompactMode(!root.controller.compactMode)
                        }

                        // Organizer tools, only where they apply.
                        PxButton {
                            objectName: "newFolderButton"
                            iconName: "folder"
                            variant: "secondary"
                            tooltip: "New folder"
                            visible: root.organizing && centerPane.width >= 360
                            onClicked: if (root.controller) root.controller.newFolder()
                        }
                        PxButton {
                            objectName: "rulesButton"
                            iconName: "settings"
                            variant: "ghost"
                            tooltip: "Auto-folder rules"
                            visible: root.organizing && centerPane.width >= 360
                            onClicked: if (root.controller) root.controller.openRules()
                        }
                        PxButton {
                            objectName: "expandAllButton"
                            iconName: "chevron"
                            iconRotation: 90
                            variant: "ghost"
                            tooltip: "Expand all folders"
                            visible: root.organizing && centerPane.width >= 640
                            onClicked: if (root.controller) root.controller.expandAll()
                        }
                        PxButton {
                            objectName: "collapseAllButton"
                            iconName: "chevron"
                            iconRotation: 270
                            variant: "ghost"
                            tooltip: "Collapse all folders"
                            visible: root.organizing && centerPane.width >= 640
                            onClicked: if (root.controller) root.controller.collapseAll()
                        }
                    }
                }

                // Views.
                Item {
                    id: viewArea
                    objectName: "workspaceViewArea"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    // Split mode: tree left, active order right.
                    SplitView {
                        anchors.fill: parent
                        visible: root.mode === "split"
                        orientation: Qt.Horizontal
                        handle: Rectangle {
                            implicitWidth: 4
                            implicitHeight: parent.height
                            color: SplitHandle.hovered || SplitHandle.pressed ? Theme.primary : Theme.border
                        }

                        ModTree {
                            id: splitTree
                            SplitView.preferredWidth: parent.width / 2
                            SplitView.minimumWidth: 170
                            controller: root.controller
                            treeModel: root.controller ? root.controller.treeModel : null
                        }

                        ModList {
                            id: splitOrder
                            SplitView.fillWidth: true
                            SplitView.minimumWidth: 170
                            controller: root.controller
                            listModel: root.controller ? root.controller.splitModel : null
                            isSplitActivePane: true
                        }
                    }

                    ModTree {
                        id: treeView
                        anchors.fill: parent
                        visible: root.mode === "tree"
                        controller: root.controller
                        treeModel: root.controller ? root.controller.treeModel : null
                    }

                    ModList {
                        id: orderView
                        anchors.fill: parent
                        visible: root.mode === "order"
                        controller: root.controller
                        listModel: root.controller ? root.controller.orderModel : null
                    }
                }

                // Bulk selection bar.
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 44
                    visible: root.controller && root.controller.selectedCount > 0
                    color: Theme.elevate2

                    Rectangle {
                        anchors.top: parent.top
                        width: parent.width
                        height: 1
                        color: Theme.border
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 8

                        Text {
                            text: root.controller ? root.controller.selectionLabel : ""
                            color: Theme.textMain
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeMd
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }

                        PxButton {
                            text: root.compactBulkBar ? "" : "Enable"
                            iconName: "check-circle"
                            variant: "ghost"
                            tooltip: "Enable selected mods"
                            onClicked: if (root.controller) root.controller.enableSelected()
                        }
                        PxButton {
                            text: root.compactBulkBar ? "" : "Disable"
                            iconName: "ban"
                            variant: "ghost"
                            tooltip: "Disable selected mods"
                            onClicked: if (root.controller) root.controller.disableSelected()
                        }
                        PxButton {
                            text: root.compactBulkBar ? "" : "Move to folder\u2026"
                            iconName: "folder"
                            variant: "ghost"
                            tooltip: "Move to folder"
                            visible: root.organizerAvailable && root.controller
                                && root.controller.selectionPlaceable
                            onClicked: if (root.controller) root.controller.moveSelectedToFolder()
                        }
                        PxButton {
                            text: root.compactBulkBar ? "" : "Tags\u2026"
                            iconName: "tag"
                            variant: "ghost"
                            tooltip: "Manage tags"
                            visible: root.organizerAvailable
                            onClicked: if (root.controller) root.controller.manageSelectedTags()
                        }
                        PxButton {
                            text: centerPane.width >= 860 ? "New folder" : ""
                            iconName: "folder"
                            variant: "ghost"
                            tooltip: "Create a folder from the selection"
                            visible: root.organizerAvailable && root.controller
                                && root.controller.selectionPlaceable
                            onClicked: if (root.controller) root.controller.createFolderFromSelection()
                        }
                        PxButton {
                            text: centerPane.width >= 860
                                ? (root.controller ? (root.controller.updateLabel || "Update") : "Update")
                                : ""
                            iconName: "download"
                            variant: "secondary"
                            tooltip: "Update selected mods"
                            visible: root.controller && root.controller.updateAvailable
                            onClicked: if (root.controller) root.controller.updateSelected()
                        }
                        PxButton {
                            text: root.compactBulkBar ? "" : "Clear"
                            iconName: "close"
                            variant: "ghost"
                            tooltip: "Clear selection"
                            onClicked: if (root.controller) root.controller.clearSelection()
                        }
                    }
                }
            }
        }

        // ── Right: details ───────────────────────────
        Rectangle {
            id: infoPane
            // Never starve the center pane: on a narrow window the details pane
            // narrows to its minimum ratio instead of overflowing the window.
            SplitView.preferredWidth: root.infoOpen
                ? Math.min(root.controller.infoWidth,
                           Math.max(280, Math.round(root.width * 0.34)))
                : 34
            SplitView.minimumWidth: root.infoOpen ? 260 : 34
            SplitView.maximumWidth: root.infoOpen ? 620 : 34
            color: Theme.elevate2

            Rectangle {
                anchors.left: parent.left
                width: 1
                height: parent.height
                color: Theme.border
            }

            ModInfo {
                id: modInfoPane
                objectName: "workspaceModInfo"
                anchors.fill: parent
                visible: root.infoOpen
                infoController: root.controller ? root.controller.modInfo : null
                onSelectMod: (uuid) => {
                    if (root.controller)
                        root.controller.selectMod(uuid)
                }
                onOpenSettings: if (root.controller) root.controller.openSettings()
            }

            // Collapse strip: one click tucks the pane away and back.
            Rectangle {
                anchors.fill: parent
                visible: !root.infoOpen
                color: Theme.elevate2

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 8

                    PxButton {
                        objectName: "infoExpandButton"
                        iconName: "chevron"
                        iconRotation: 180
                        variant: "ghost"
                        tooltip: "Show details"
                        onClicked: if (root.controller) root.controller.setInfoCollapsed(false)
                    }

                    Item {
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 48

                        Text {
                            anchors.centerIn: parent
                            width: 48
                            horizontalAlignment: Text.AlignHCenter
                            text: "Details"
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                            rotation: 90
                            transformOrigin: Item.Center
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    z: -1
                    onClicked: if (root.controller) root.controller.setInfoCollapsed(false)
                }
            }

            PxButton {
                objectName: "infoCollapseButton"
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 4
                z: 10
                implicitWidth: 24
                implicitHeight: 24
                iconName: "chevron"
                variant: "ghost"
                tooltip: "Hide details"
                visible: root.infoOpen
                onClicked: if (root.controller) root.controller.setInfoCollapsed(true)
            }
        }
    }

    // ── Prompts & dialogs ────────────────────────────
    ConfirmDialog {
        id: promptDialog
        parent: root
        onConfirmed: {
            if (root.controller) root.controller.resolvePrompt(2)
        }
        onRejected: {
            if (root.controller)
                root.controller.resolvePrompt(0)
        }
        onExtraChosen: {
            if (root.controller)
                root.controller.resolvePrompt(1)
        }
    }

    FolderNameDialog {
        id: folderNameDialog
        parent: root
        onNameAccepted: (name) => {
            if (root.controller) root.controller.submitFolderName(name)
        }
    }

    FolderPickerDialog {
        id: folderPicker
        parent: root
        onFolderChosen: (folderId) => {
            if (root.controller) root.controller.submitFolderChoice(folderId)
        }
    }

    RuleEditorDialog {
        id: ruleEditor
        parent: root
        controller: root.controller
    }

    function refreshTagEditor() {
        if (!root.controller)
            return
        tagEditor.tagRows = root.controller.tagRows
        tagEditor.selectedCount = root.controller.selectedTagCount
        tagEditor.errorMessage = root.controller.editorError
    }

    TagEditor {
        id: tagEditor
        parent: root
        controller: root.controller
        tagRows: root.controller ? root.controller.tagRows : []
        selectedCount: root.controller ? root.controller.selectedTagCount : 0
        errorMessage: root.controller ? root.controller.editorError : ""
        visible: false
        onCreateRequested: (name, color) => {
            if (root.controller)
                root.controller.createTag(name, color)
        }
        onUpdateRequested: (id, name, color) => {
            if (root.controller)
                root.controller.updateTag(id, name, color)
        }
        onDeleteRequested: id => {
            if (root.controller)
                root.controller.deleteTag(id)
        }
        onAssignmentRequested: (id, add) => {
            if (root.controller)
                root.controller.assignTag(id, add)
        }
    }

    StartupImpactDialog {
        id: startupImpact
        parent: root
    }

    Connections {
        target: root.controller

        function onPromptChanged() {
            var prompt = root.controller.prompt
            if (!prompt || !prompt.kind)
                return
            promptDialog.message = prompt.message || ""
            promptDialog.detail = prompt.detail || ""
            promptDialog.acceptText = prompt.acceptText || "OK"
            promptDialog.rejectText = prompt.rejectText || "Cancel"
            promptDialog.variant = prompt.variant || "primary"
            promptDialog.openPrompt(prompt)
        }
        function onRulesEditorRequested() { ruleEditor.openEditor() }
        function onRulesSaved() { ruleEditor.accept() }
        function onRulesClosed() { ruleEditor.closeEditor() }
        function onTagEditorRequested() {
            root.refreshTagEditor()
            tagEditor.open()
        }
        function onTagCreated() {
            root.refreshTagEditor()
            tagEditor.clearInputs()
        }
        function onTagUpdated() { root.refreshTagEditor() }
        function onSelectionChanged() { root.refreshTagEditor() }
        function onOrganizerChanged() { root.refreshTagEditor() }
        function onFolderNameRequested(title, initial, verb) {
            root.openFolderName(title, initial, verb)
        }
        function onRenameFolderRequested(title, initial) {
            root.openFolderName(title, initial, "Rename")
        }
        function onFolderPickerRequested(title) { root.openFolderPicker(title) }
        function onScrollToModRequested(uuid) {
            var list = root.mode === "split" ? splitOrder : orderView
            var row = root.controller.rowForUuid(uuid)
            if (row >= 0)
                list.revealRow(row, uuid)
        }
        function onExplainModRequested(uuid) {
            modInfoPane.compareWith(uuid)
        }
        function onStartupImpactRequested() { openStartupImpact() }
    }

    // Controller readiness drives the initial dialog state.
    Connections {
        target: root.controller ? root.controller.modInfo : null
        function onHealthChanged() {}
    }

    function openStartupImpact() {
        if (!root.controller)
            return
        root.controller.startupImpactData().then(function(data) {
            if (!data || !data.summary)
                return
            var key = root.controller.isHighlighted ? "" : ""
            startupImpact.selectedKey = root.controller.selectedUuid
            startupImpact.openWithData(data, key)
        })
    }

    // Context menus.
    PxMenu {
        id: modMenu
        parent: root
        property var uuids: []

        PxMenuItem {
            text: "Enable"
            visible: modMenu.info ? modMenu.info.anyInactive : false
            onClicked: if (root.controller) root.controller.enableSelected()
        }
        PxMenuItem {
            text: "Disable"
            visible: modMenu.info ? modMenu.info.anyActive : false
            onClicked: if (root.controller) root.controller.disableSelected()
        }
        PxMenuItem {
            text: "Move to folder\u2026"
            visible: modMenu.info ? modMenu.info.canPlace : false
            onClicked: if (root.controller) root.controller.moveSelectedToFolder()
        }
        PxMenuItem {
            text: "Manage tags\u2026"
            onClicked: if (root.controller) root.controller.manageSelectedTags()
        }
        PxMenuItem {
            text: "Create folder from selection\u2026"
            visible: modMenu.info ? modMenu.info.canPlace : false
            onClicked: if (root.controller) root.controller.createFolderFromSelection()
        }
        PxMenuItem {
            text: "Update"
            visible: modMenu.info ? modMenu.info.canUpdate : false
            onClicked: if (root.controller) root.controller.updateSelected()
        }
        PxMenuItem {
            text: "Explain load order"
            visible: modMenu.uuids.length === 1
            onClicked: if (root.controller && modMenu.uuids.length > 0)
                root.controller.explainOrderForMod(modMenu.uuids[0])
        }
        PxMenuItem {
            text: "Copy package ID"
            visible: modMenu.uuids.length === 1
            onClicked: if (root.controller && modMenu.uuids.length > 0)
                root.controller.copyPackageId(modMenu.uuids[0])
        }
        PxMenuItem {
            text: "Open folder"
            visible: modMenu.uuids.length === 1
            onClicked: if (root.controller && modMenu.uuids.length > 0)
                root.controller.openModFolder(modMenu.uuids[0])
        }
        PxMenuItem {
            text: "Open Workshop page"
            visible: modMenu.uuids.length === 1
            onClicked: if (root.controller && modMenu.uuids.length > 0)
                root.controller.openModUrl(modMenu.uuids[0])
        }

        property var info: null
    }

    PxMenu {
        id: folderMenu
        parent: root
        property var info: null

        PxMenuItem {
            text: "Rename\u2026"
            onClicked: if (root.controller) root.controller.renameFolderFromMenu()
        }
        PxMenuItem {
            text: "New subfolder\u2026"
            visible: folderMenu.info ? folderMenu.info.canCreateSubfolder : false
            onClicked: if (root.controller) root.controller.newSubfolderFromMenu()
        }
        PxMenuItem {
            text: "Move to\u2026"
            onClicked: if (root.controller) root.controller.moveFolderFromMenu()
        }
        PxMenuItem {
            text: "Delete\u2026"
            onClicked: if (root.controller) root.controller.deleteFolderFromMenu()
        }
    }

    Connections {
        target: root.controller
        function onContextMenuRequested(info) {
            if (!info)
                return
            const anchorX = root.width / 2 - 120
            const anchorY = Math.max(48, root.height / 3)
            if (info.kind === "folder") {
                folderMenu.info = info
                folderMenu.popup(root, anchorX, anchorY)
            } else {
                modMenu.info = info
                modMenu.uuids = info.uuids || []
                modMenu.popup(root, anchorX, anchorY)
            }
        }
    }
}
