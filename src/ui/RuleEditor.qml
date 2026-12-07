import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

FocusScope {
    id: root
    objectName: "organizerRuleEditor"
    implicitWidth: 900
    implicitHeight: 640
    property bool opened: false
    visible: opened
    focus: opened

    // Set by RuleEditorDialog: PxDialog then owns the rounded corners, the 1px
    // border and the footer, so the embedded editor drops its own.
    property bool embedded: false

    // Escape/Cancel in the host dialog: RuleEditorDialog maps this to reject().
    signal cancelRequested()

    // Injected by WorkspaceView; the fallback keeps the QWidget-hosted editor
    // working until OrganizerViewPanel is retired.
    property var controller: null
    readonly property var panel: controller !== null && controller !== undefined
        ? controller
        : (typeof organizerPanel !== "undefined" ? organizerPanel : null)
    readonly property bool hasOrganizer: panel !== null

    property var ruleRows: hasOrganizer ? panel.ruleRows : []
    property var ruleFolders: hasOrganizer ? panel.ruleFolders : []
    property string errorMessage: hasOrganizer ? panel.editorError : ""


    readonly property var fieldOptions: [
        { text: "Package ID", value: "package_id" },
        { text: "Name", value: "name" },
        { text: "Author", value: "author" }
    ]

    readonly property var opOptions: [
        { text: "Prefix", value: "prefix" },
        { text: "Contains", value: "contains" },
        { text: "Equals", value: "equals" }
    ]

    readonly property bool hasFolders: ruleFolders.length > 0
    property var preview: ({ counts: [], assignable: 0 })
    property int previewRevision: 0
    property bool previewPending: false

    function schedulePreview() {
        if (!opened || loadingDraft || !hasOrganizer || !panel.ready)
            return
        previewRevision++
        previewPending = true
        previewTimer.restart()
    }

    Timer {
        id: previewTimer
        interval: 100
        onTriggered: {
            if (root.opened && root.hasOrganizer && root.panel.ready)
                root.panel.requestRulePreview(root.draftRules(), root.previewRevision)
        }
    }

    property bool loadingDraft: false
    property int draftRevision: 0
    property var loadedRows: []
    property bool draftDirty: false

    function refreshDirty() {
        draftDirty = !draftMatches(ruleRows)
    }


    function draftMatches(rows) {
        if (draftModel.count !== rows.length)
            return false
        for (var i = 0; i < rows.length; ++i) {
            var d = draftModel.get(i)
            var r = rows[i]
            if (d.field !== r.field || d.op !== r.op || d.pattern !== r.pattern
                    || d.folder_id !== r.folder_id)
                return false
        }
        return true
    }

    function findFolderIndex(fid) {
        return Math.max(0, ruleFolders.findIndex(folder => folder.id === fid))
    }

    function markDraftDirty() {
        if (!loadingDraft)
            draftRevision++
    }

    ListModel {
        id: draftModel
        onDataChanged: root.markDraftDirty()
        onRowsInserted: root.markDraftDirty()
        onRowsRemoved: root.markDraftDirty()
        onRowsMoved: root.markDraftDirty()
        onModelReset: root.markDraftDirty()
    }

    function loadDraft() {
        loadingDraft = true
        draftModel.clear()
        for (var i = 0; i < ruleRows.length; ++i) {
            var r = ruleRows[i]
            draftModel.append({
                field: r.field,
                op: r.op,
                pattern: r.pattern,
                folder_id: r.folder_id
            })
        }
        loadedRows = ruleRows
        loadingDraft = false
        draftRevision++
        refreshDirty()
    }

    onRuleRowsChanged: {
        if ((!opened || draftMatches(loadedRows)) && !draftMatches(ruleRows))
            loadDraft()
        refreshDirty()
        schedulePreview()
    }
    onDraftRevisionChanged: {
        refreshDirty()
        schedulePreview()
    }

    function addRule() {
        if (!hasFolders)
            return
        draftModel.append({
            field: "package_id",
            op: "prefix",
            pattern: "",
            folder_id: ruleFolders[0].id
        })
    }

    function removeRule(index) {
        if (index >= 0 && index < draftModel.count)
            draftModel.remove(index)
    }
    function setRulePattern(index, pattern) {
        draftModel.setProperty(index, "pattern", pattern)
    }

    function moveUp(index) {
        if (index > 0 && index < draftModel.count)
            draftModel.move(index, index - 1, 1)
    }

    function moveDown(index) {
        if (index >= 0 && index < draftModel.count - 1)
            draftModel.move(index, index + 1, 1)
    }

    function draftRules() {
        var rules = []
        for (var i = 0; i < draftModel.count; ++i) {
            var row = draftModel.get(i)
            rules.push({
                field: String(row.field),
                op: String(row.op),
                pattern: String(row.pattern),
                folder_id: parseInt(row.folder_id, 10)
            })
        }
        return rules
    }

    function submitRules() {
        if (hasOrganizer)
            root.panel.saveRules(draftRules())
    }


    Connections {
        target: root.hasOrganizer ? root.panel : null
        function onRulesSaved() {
            if (root.hasOrganizer)
                root.panel.closeRules()
        }
        function onRulePreviewReady(revision, result) {
            if (root.opened && revision === root.previewRevision) {
                root.preview = result
                root.previewPending = false
            }
        }
    }

    function prepareForOpen() {
        if (!draftMatches(ruleRows))
            loadDraft()
        opened = true
        schedulePreview()
        refreshDirty()
    }

    function closeEditor() {
        opened = false
        previewTimer.stop()
        previewRevision++
        previewPending = false
    }

    Rectangle {
        anchors.fill: parent
        visible: !root.embedded
        color: Theme.elevate2
    }

    ColumnLayout {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: footerLoader.top
        anchors.margins: 16
        spacing: 10

        Text {
            Layout.fillWidth: true
            text: "Evaluated top to bottom: first match wins. Rules choose folders only for mods without a manual placement. Moving a mod manually always takes priority; saving updates rule-based folders immediately."
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            PxButton {
                objectName: "organizerAddRule"
                text: "Add rule"
                variant: "secondary"
                enabled: root.hasFolders
                tooltip: root.hasFolders ? "" : "Create a folder first"
                onClicked: root.addRule()
            }

            PxButton {
                objectName: "organizerAddStandardRules"
                text: "Add standard rules"
                variant: "secondary"
                enabled: !root.draftDirty
                tooltip: "Add the built-in set of common folders and rules"
                onClicked: if (root.hasOrganizer) root.panel.addStandardRules()
            }

            Item { Layout.fillWidth: true }

            Text {
                text: draftModel.count === 1 ? "1 rule" : draftModel.count + " rules"
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
            }
        }

        ErrorBanner {
            objectName: "organizerRuleError"
            Layout.fillWidth: true
            text: root.errorMessage
        }

        ScrollView {
            id: scrollArea
            // A ScrollView never positions a bar supplied to ScrollBar.vertical
            // (only the style's own bar carries geometry), so place it here.
            ScrollBar.vertical: PxScrollBar {
                x: scrollArea.mirrored ? 0 : scrollArea.width - width
                y: scrollArea.topPadding
                height: scrollArea.availableHeight
            }
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            objectName: "organizerRuleScrollArea"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth - Theme.scrollbarWidth
            contentHeight: rulesColumn.height

            Column {
                id: rulesColumn
                width: scrollArea.availableWidth - Theme.scrollbarWidth
                height: childrenRect.height
                spacing: 6

                Repeater {
                    objectName: "organizerRuleRepeater"
                    model: draftModel

                    delegate: Rectangle {
                        id: rowItem
                        objectName: "organizerRuleRow"
                        required property int index
                        required property string field
                        required property string op
                        required property string pattern
                        required property int folder_id

                        width: rulesColumn.width
                        height: implicitHeight
                        implicitHeight: rowCol.implicitHeight + 12
                        color: Theme.elevate1
                        border.color: Theme.border
                        border.width: 1
                        radius: Theme.radiusSm

                        ColumnLayout {
                            id: rowCol
                            anchors.fill: parent
                            anchors.margins: 6
                            spacing: 3

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                Text {
                                    text: String(rowItem.index + 1)
                                    color: Theme.textDim
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeSm
                                    Layout.preferredWidth: 16
                                    horizontalAlignment: Text.AlignHCenter
                                }

                                PxComboBox {
                                    objectName: "organizerRuleField"
                                    Layout.preferredWidth: 76
                                    model: root.fieldOptions
                                    textRole: "text"
                                    valueRole: "value"
                                    currentIndex: Math.max(0, indexOfValue(rowItem.field))
                                    onActivated: draftModel.setProperty(rowItem.index, "field", currentValue)
                                }

                                PxComboBox {
                                    objectName: "organizerRuleOperator"
                                    Layout.preferredWidth: 72
                                    model: root.opOptions
                                    textRole: "text"
                                    valueRole: "value"
                                    currentIndex: Math.max(0, indexOfValue(rowItem.op))
                                    onActivated: draftModel.setProperty(rowItem.index, "op", currentValue)
                                }

                                PxTextField {
                                    objectName: "organizerRulePattern"
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 60
                                    text: rowItem.pattern
                                    placeholderText: "Pattern…"
                                    onTextEdited: root.setRulePattern(rowItem.index, text)
                                }

                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: 24
                                spacing: 5
                                Text {
                                    text: "→"
                                    color: Theme.textMuted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeMd
                                }

                                PxComboBox {
                                    objectName: "organizerRuleFolder"
                                    Layout.preferredWidth: 120
                                    Layout.minimumWidth: 90
                                    model: root.ruleFolders
                                    textRole: "name"
                                    valueRole: "id"
                                    currentIndex: root.findFolderIndex(rowItem.folder_id)
                                    onActivated: draftModel.setProperty(rowItem.index, "folder_id", currentValue)
                                }

                                PxButton {
                                    objectName: "organizerRuleUp"
                                    variant: "ghost"
                                    iconName: "chevron-down"
                                    iconRotation: 180
                                    Layout.preferredWidth: 32
                                    Layout.preferredHeight: 32
                                    tooltip: "Move rule up"
                                    enabled: rowItem.index > 0
                                    onClicked: root.moveUp(rowItem.index)
                                }

                                PxButton {
                                    objectName: "organizerRuleDown"
                                    variant: "ghost"
                                    iconName: "chevron-down"
                                    Layout.preferredWidth: 32
                                    Layout.preferredHeight: 32
                                    tooltip: "Move rule down"
                                    enabled: rowItem.index < draftModel.count - 1
                                    onClicked: root.moveDown(rowItem.index)
                                }

                                PxButton {
                                    objectName: "organizerRuleRemove"
                                    variant: "danger"
                                    iconName: "trash"
                                    Layout.preferredWidth: 32
                                    Layout.preferredHeight: 32
                                    tooltip: "Remove rule"
                                    onClicked: root.removeRule(rowItem.index)
                                }
                            }

                            Text {
                                objectName: "organizerRuleHits"
                                Layout.leftMargin: 24
                                text: {
                                    if (root.previewPending)
                                        return "Updating matches…"
                                    var hits = root.preview.counts[rowItem.index] || 0
                                    return hits + (hits === 1 ? " mod matches first here" : " mods match first here")
                                }
                                color: Theme.textDim
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeSm
                            }
                        }
                    }
                }
            }
        }

        Text {
            objectName: "organizerRuleAssignable"
            Layout.fillWidth: true
            text: root.previewPending ? "Updating matches…" :
                root.preview.assignable + " currently ungrouped "
                + (root.preview.assignable === 1 ? "mod would" : "mods would")
                + " be assigned by these rules"
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
        }
    }

    EmptyState {
        anchors.centerIn: parent
        width: parent.width - 64
        visible: draftModel.count === 0
        iconName: "folder"
        title: root.hasFolders ? "No rules configured" : "No folders available"
        detail: root.hasFolders ? "Click “Add rule” to create one." : "Create a folder first."
    }

    Loader {
        id: footerLoader
        // Embedded, RuleEditorDialog hosts these buttons in the dialog's own
        // PxDialogFooter; loading ours would duplicate them.
        active: !root.embedded
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        sourceComponent: PxDialogFooter {
            PxButton {
                objectName: "organizerCancelRules"
                text: "Cancel"
                variant: "ghost"
                onClicked: {
                    root.cancelRequested()
                    if (root.hasOrganizer)
                        root.panel.closeRules()
                }
            }

            PxButton {
                objectName: "organizerSaveRules"
                text: "Save"
                variant: "primary"
                onClicked: root.submitRules()
            }
        }
    }
}
