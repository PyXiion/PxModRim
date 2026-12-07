import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

Rectangle {
    id: root
    color: Theme.elevate2
    clip: true

    // Injected by WorkspaceView. The direct properties stay for the Qt Widget
    // host and for tests that bind them without a controller.
    property var infoController: null
    property var info: null
    property string description: ""
    property string previewUrl: ""
    property var startup: null
    readonly property bool startupKnown: startup !== null && startup !== undefined
    property bool descExpanded: false
    property bool downloadsBusy: false
    property bool updatingThis: false
    property bool neededExpanded: false
    property var loadOrder: null
    property var health: null

    readonly property var controller: infoController
    readonly property var infoData: controller ? controller.info
        : (info !== null && info !== undefined ? info : null)
    readonly property bool hasInfo: infoData !== null && infoData !== undefined
    readonly property string descriptionText: controller ? controller.description : description
    readonly property string preview: controller ? controller.previewUrl : previewUrl
    readonly property bool expanded: controller ? controller.descExpanded : descExpanded
    readonly property var startupData: controller ? controller.startup : startup
    readonly property bool startupReadyValue: startupData !== null && startupData !== undefined
    readonly property bool busyValue: controller ? controller.downloadsBusy : downloadsBusy
    readonly property bool updatingValue: controller ? controller.updatingThis : updatingThis
    readonly property var healthData: controller ? controller.modpackHealth : (health || ({}))
    readonly property var loadOrderData: controller ? controller.loadOrderInfo : (loadOrder || ({}))

    component IconAction: PxButton {
        implicitHeight: 24
        implicitWidth: 24
        variant: "ghost"
    }

    signal openFolder()
    signal openUrl()
    signal updateMods()
    signal selectMod(string uuid)
    signal copyText(string text)
    signal openStartupDetails()
    signal descToggled(bool expanded)
    signal openSettings()

    function callController(name, ...args) {
        if (!controller)
            return
        if (typeof controller[name] === "function")
            controller[name](...args)
    }

    function openFolderAction() {
        if (controller)
            controller.openFolder()
        else
            root.openFolder()
    }

    readonly property var statusData: hasInfo ? infoData.status : null
    readonly property color levelColor: !statusData ? Theme.textMuted
        : statusData.level === "error" ? Theme.danger
        : statusData.level === "warning" ? Theme.warning
        : Theme.success
    readonly property color levelBg: !statusData ? Theme.elevate3
        : statusData.level === "error" ? Theme.dangerBg
        : statusData.level === "warning" ? Theme.warningBg
        : Theme.successBg

    function stateColor(state) {
        return state === "active" ? Theme.success : state === "inactive" ? Theme.warning : Theme.danger
    }
    function stateBg(state) {
        return state === "active" ? Theme.successBg : state === "inactive" ? Theme.warningBg : Theme.dangerBg
    }
    function stateMark(state) {
        return state === "active" ? "\u2713 " : state === "inactive" ? "\u25CF " : "\u2715 "
    }
    function stateHint(state) {
        return state === "active" ? "Active" : state === "inactive" ? "Installed but not active" : "Not installed"
    }

    component Card: Rectangle {
        default property alias content: column.data
        property color tint: "transparent"
        property color edge: Theme.border
        Layout.fillWidth: true
        implicitHeight: column.implicitHeight + 24
        radius: Theme.radiusMd
        color: Theme.elevate3
        border.width: 1
        border.color: edge

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: parent.tint
        }

        ColumnLayout {
            id: column
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8
        }
    }

    // Badge that jumps to another mod when it has a uuid.
    component ModBadge: PxBadge {
        property string uuid: ""
        readonly property bool linked: uuid.length > 0

        HoverHandler {
            id: badgeHover
            enabled: parent.linked
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            enabled: parent.linked
            onTapped: root.selectMod(parent.uuid)
        }
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: Theme.textMain
            opacity: badgeHover.hovered ? 0.12 : 0
        }
    }

    component CardLabel: Text {
        Layout.fillWidth: true
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
        font.weight: Font.Bold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.8
    }

    component Kpi: ColumnLayout {
        property string value: ""
        property string label: ""
        property color valueColor: Theme.textMain
        signal clicked()

        spacing: 1
        Text {
            text: parent.value
            color: parent.valueColor
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXl
            font.weight: Font.Bold
        }
        Text {
            text: parent.label
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: parent.clicked() }
    }

    function resetScroll() {
        flick.contentY = 0
        neededExpanded = false
        loadOrderCompare = ""
    }

    property string loadOrderCompare: ""
    property var explanation: null

    function compareWith(uuid) {
        loadOrderCompare = uuid
        explanation = uuid.length > 0 && controller
            ? controller.explainOrderWith(uuid) : null
    }

    Flickable {
        id: flick
        objectName: "flick"
        anchors.fill: parent
        visible: true
        contentHeight: page.implicitHeight + 28
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: PxScrollBar {}

        ColumnLayout {
            id: page
            x: 14
            y: 14
            width: parent.width - 28
            spacing: 12

            // ─────────────────────────────────────────────
            // Unselected: modpack health overview
            // ─────────────────────────────────────────────
            ColumnLayout {
                Layout.fillWidth: true
                visible: !root.hasInfo
                spacing: 12

                Card {
                    Layout.fillWidth: true
                    visible: !root.healthData.hasGamePath

                    CardLabel { text: "Game folder" }
                    Text {
                        Layout.fillWidth: true
                        text: "PxModRim does not know where RimWorld lives yet, so no mods can be loaded."
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeMd
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        spacing: 8
                        PxButton {
                            objectName: "healthOpenSettings"
                            text: "Open Settings"
                            variant: "primary"
                            onClicked: root.controller
                                ? root.controller.openSettings()
                                : root.openSettings()
                        }
                        PxButton {
                            objectName: "healthDetect"
                            text: "Auto-detect"
                            variant: "secondary"
                            onClicked: root.callController("autoDetectGamePath")
                        }
                    }
                }

                Card {
                    Layout.fillWidth: true
                    CardLabel { text: "Modpack health" }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 3
                        columnSpacing: 18
                        rowSpacing: 10

                        Kpi {
                            objectName: "healthActive"
                            value: String(root.healthData.activeCount ?? 0)
                            label: "Active"
                            valueColor: Theme.success
                            onClicked: root.callController("filterByKey", "active")
                        }
                        Kpi {
                            objectName: "healthTotal"
                            value: String(root.healthData.totalCount ?? 0)
                            label: "Installed"
                            onClicked: root.callController("filterByKey", "all")
                        }
                        Kpi {
                            objectName: "healthErrors"
                            value: String(root.healthData.errorCount ?? 0)
                            label: "With errors"
                            valueColor: (root.healthData.errorCount ?? 0) > 0 ? Theme.danger : Theme.textMain
                            onClicked: root.callController("filterByKey", "errors")
                        }
                        Kpi {
                            objectName: "healthWarnings"
                            value: String(root.healthData.warningCount ?? 0)
                            label: "With warnings"
                            valueColor: (root.healthData.warningCount ?? 0) > 0 ? Theme.warning : Theme.textMain
                            onClicked: root.callController("filterByKey", "warnings")
                        }
                        Kpi {
                            objectName: "healthStartup"
                            value: root.healthData.startupAvailable
                                ? String(root.healthData.startupTotalText)
                                : "\u2014"
                            label: "Startup"
                            onClicked: if (root.healthData.startupAvailable)
                                           root.controller
                                               ? root.controller.openStartupImpact()
                                               : root.openStartupDetails()
                        }
                    }
                }

                Card {
                    Layout.fillWidth: true
                    tint: Theme.dangerBg
                    edge: Theme.danger
                    visible: (root.healthData.missingDepCount ?? 0) > 0

                    CardLabel { text: "Missing dependencies" }
                    Text {
                        Layout.fillWidth: true
                        text: {
                            var count = root.healthData.missingDepCount ?? 0
                            return count === 1
                                ? "An active mod needs a mod that is installed but not active."
                                : count + " active mods need mods that are installed but not active."
                        }
                        color: Theme.textMain
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeMd
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        spacing: 8
                        PxButton {
                            objectName: "healthEnableMissing"
                            text: "Enable " + (root.healthData.missingDepCount ?? 0)
                                  + ((root.healthData.missingDepCount ?? 0) === 1
                                     ? " missing dependency" : " missing dependencies")
                            variant: "primary"
                            onClicked: root.callController("enableMissingDeps")
                        }
                    }
                }

                Card {
                    Layout.fillWidth: true
                    visible: {
                        var issues = root.healthData.topIssues
                        return issues !== undefined && issues !== null && issues.length > 0
                    }

                    CardLabel { text: "Active issues" }
                    Repeater {
                        model: root.healthData.topIssues || []
                        delegate: Rectangle {
                            id: issueRow
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: issueText.implicitHeight + 12
                            radius: Theme.radiusSm
                            color: issueMouse.containsMouse ? Theme.elevate4 : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 6
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 6
                                    Layout.preferredHeight: 6
                                    radius: 3
                                    color: issueRow.modelData.isError ? Theme.danger : Theme.warning
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Text {
                                        Layout.fillWidth: true
                                        text: issueRow.modelData.name
                                        color: Theme.textMain
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSizeMd
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        id: issueText
                                        Layout.fillWidth: true
                                        text: issueRow.modelData.title || ""
                                        color: Theme.textDim
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSizeXs
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }
                            MouseArea {
                                id: issueMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.selectMod(issueRow.modelData.uuid)
                            }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    text: "Select any mod in the workspace to inspect dependencies, rules, startup time, and details."
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }

            // ─────────────────────────────────────────────
            // Selected mod
            // ─────────────────────────────────────────────
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.hasInfo
                spacing: 12

                // Scrollable preview banner.
                Item {
                    Layout.fillWidth: true
                    implicitHeight: previewImage.height
                    visible: root.preview.length > 0

                    Image {
                        id: previewImage
                        objectName: "previewBanner"
                        width: page.width
                        height: Math.min(220, width * 9 / 16)
                        visible: root.preview.length > 0 && status !== Image.Error
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                        source: root.preview.length > 0 ? root.preview : ""
                        sourceSize.width: Math.max(1, Math.round(width * 2))
                        cache: false
                    }
                }

                // Header: title, author/package id, quick actions.
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        objectName: "modTitle"
                        Layout.fillWidth: true
                        text: root.hasInfo ? (root.infoData.name || "") : ""
                        color: Theme.textMain
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXl
                        font.weight: Font.Bold
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: {
                            if (!root.hasInfo)
                                return ""
                            var parts = []
                            if (root.infoData.author)
                                parts.push(root.infoData.author)
                            if (root.infoData.packageId)
                                parts.push(root.infoData.packageId)
                            return parts.join(" \u00B7 ")
                        }
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm
                        elide: Text.ElideMiddle
                    }

                    RowLayout {
                        spacing: 6
                        Layout.topMargin: 2

                        PxButton {
                            objectName: "modOpenFolder"
                            text: "Open folder"
                            iconName: "folder"
                            variant: "secondary"
                            visible: root.hasInfo && root.infoData.canOpenFolder
                            onClicked: root.openFolderAction()
                        }
                        PxButton {
                            objectName: "modOpenUrl"
                            text: "Workshop"
                            iconName: "link"
                            variant: "secondary"
                            visible: root.hasInfo && root.infoData.url.length > 0
                            onClicked: root.controller ? root.controller.openUrl() : root.openUrl()
                        }
                        PxButton {
                            objectName: "modUpdate"
                            text: root.updatingValue ? "Updating\u2026" : "Update"
                            iconName: "download"
                            variant: "secondary"
                            visible: root.hasInfo && root.infoData.canUpdate
                            enabled: !root.busyValue && !root.updatingValue
                            onClicked: root.controller ? root.controller.updateMod() : root.updateMods()
                        }
                    }
                }

                // Status.
                Card {
                    tint: root.levelBg
                    edge: root.statusData && root.statusData.level !== "ok" ? root.levelColor : Theme.border

                    Flow {
                        Layout.fillWidth: true
                        spacing: 6

                        PxBadge {
                            objectName: "statusBadge"
                            text: root.statusData ? root.statusData.title : ""
                            textColor: root.levelColor
                            fillColor: root.levelBg
                        }
                        PxBadge {
                            visible: root.hasInfo && root.infoData.version.known
                            text: root.hasInfo && root.infoData.version.ok
                                ? "\u2713 Supports " + root.infoData.version.target
                                : "\u2715 No " + (root.hasInfo ? root.infoData.version.target : "") + " support"
                            textColor: root.hasInfo && root.infoData.version.ok ? Theme.success : Theme.warning
                            fillColor: root.hasInfo && root.infoData.version.ok ? Theme.successBg : Theme.warningBg
                        }
                        PxBadge {
                            visible: root.statusData !== null && root.statusData.obsolete
                            text: "Obsolete"
                            textColor: Theme.warning
                            fillColor: Theme.warningBg
                        }
                    }

                    Text {
                        objectName: "statusPosition"
                        Layout.fillWidth: true
                        text: !root.statusData ? ""
                            : root.statusData.active
                                ? "Active \u00B7 position #" + root.statusData.position + " of " + root.statusData.total
                                : "Inactive"
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeMd
                    }

                    Repeater {
                        model: root.statusData ? root.statusData.issues : []

                        delegate: ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                text: modelData.title
                                color: modelData.isError ? Theme.danger : Theme.warning
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeMd
                                font.weight: Font.Bold
                                wrapMode: Text.WordWrap
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: modelData.detail.length > 0
                                text: modelData.detail
                                color: Theme.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeSm
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }

                // Load order & rules.
                Card {
                    objectName: "loadOrderCard"
                    Layout.fillWidth: true
                    edge: Theme.border

                    CardLabel { text: "Load order & rules" }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        PxBadge {
                            objectName: "tierBadge"
                            visible: (root.loadOrderData.tier || "").length > 0
                            text: root.loadOrderData.tier || ""
                            textColor: Theme.primary
                            fillColor: Theme.primaryBg
                        }
                        Text {
                            objectName: "tierReason"
                            Layout.fillWidth: true
                            text: root.loadOrderData.reason || ""
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeSm
                            wrapMode: Text.WordWrap
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: "Compare order with\u2026"
                            Layout.maximumWidth: page.width * 0.45
                            elide: Text.ElideRight
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeSm
                        }
                        PxComboBox {
                            objectName: "compareOrderCombo"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 96
                            Layout.maximumWidth: 240
                            model: {
                                var rows = []
                                var candidates = root.loadOrderData.candidates || []
                                if (candidates.length > 0)
                                    rows.push("Choose a mod\u2026")
                                for (var i = 0; i < candidates.length; ++i)
                                    rows.push(candidates[i].name)
                                return rows
                            }
                            enabled: (root.loadOrderData.candidates || []).length > 0
                            onActivated: (index) => {
                                var candidates = root.loadOrderData.candidates || []
                                if (index <= 0 || index > candidates.length)
                                    root.compareWith("")
                                else
                                    root.compareWith(candidates[index - 1].uuid)
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        visible: root.explanation !== null && root.explanation !== undefined
                            && (root.explanation.summary || "").length > 0

                        Text {
                            objectName: "orderExplanation"
                            Layout.fillWidth: true
                            text: root.explanation ? root.explanation.summary : ""
                            color: Theme.textMain
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeMd
                            wrapMode: Text.WordWrap
                        }

                        Repeater {
                            model: root.explanation ? (root.explanation.chain || []) : []
                            delegate: Text {
                                required property var modelData
                                Layout.fillWidth: true
                                text: modelData.fromName + " \u2192 " + modelData.toName
                                    + "  [" + modelData.edgeLabel + ", " + modelData.originLabel + "]"
                                color: Theme.textDim
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.fontSizeXs
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }

                // Relationships.
                Card {
                    visible: root.hasInfo
                    CardLabel { text: "Requires" }
                    Text {
                        visible: root.hasInfo && root.infoData.needs.length === 0
                        text: "No dependencies"
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeMd
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        visible: root.hasInfo && root.infoData.needs.length > 0

                        Repeater {
                            model: root.hasInfo ? root.infoData.needs : []
                            delegate: ModBadge {
                                uuid: modelData.uuid
                                text: root.stateMark(modelData.state) + modelData.name
                                textColor: root.stateColor(modelData.state)
                                fillColor: root.stateBg(modelData.state)
                                tooltip: root.stateHint(modelData.state) + (modelData.uuid.length > 0 ? " \u2014 click to open" : "")
                            }
                        }
                    }

                    CardLabel {
                        Layout.topMargin: 4
                        visible: root.hasInfo && root.infoData.conflicts.length > 0
                        text: "Conflicts with (active)"
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        visible: root.hasInfo && root.infoData.conflicts.length > 0

                        Repeater {
                            model: root.hasInfo ? root.infoData.conflicts : []
                            delegate: PxBadge {
                                text: "\u2715 " + modelData
                                textColor: Theme.danger
                                fillColor: Theme.dangerBg
                            }
                        }
                    }

                    CardLabel {
                        Layout.topMargin: 4
                        visible: root.hasInfo && root.infoData.neededBy.length > 0
                        text: "Needed by"
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        visible: root.hasInfo && root.infoData.neededBy.length > 0

                        Repeater {
                            model: !root.hasInfo ? [] : root.neededExpanded ? root.infoData.neededBy : root.infoData.neededBy.slice(0, 6)
                            delegate: ModBadge {
                                uuid: modelData.uuid
                                text: modelData.name
                                tooltip: "Click to open"
                                textColor: Theme.textMuted
                                fillColor: Theme.elevate4
                            }
                        }
                        Text {
                            visible: root.hasInfo && root.infoData.neededBy.length > 6
                            text: root.neededExpanded ? "Show less" : "+" + (root.hasInfo ? root.infoData.neededBy.length - 6 : 0) + " more"
                            color: Theme.primary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                            height: 20
                            verticalAlignment: Text.AlignVCenter

                            TapHandler { onTapped: root.neededExpanded = !root.neededExpanded }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                    }
                }

                // Description.
                Card {
                    visible: root.descriptionText.length > 0

                    CardLabel { text: "Description" }
                    Item {
                        id: descClip
                        FontMetrics { id: descMetrics; font: descText.font }
                        readonly property real collapsedHeight: root.descriptionText.indexOf("<img") >= 0 ? 220 : descMetrics.lineSpacing * 4
                        readonly property bool overflows: descText.implicitHeight > collapsedHeight + 1
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.expanded ? descText.implicitHeight
                            : Math.min(descText.implicitHeight, collapsedHeight)
                        clip: true

                        Rectangle {
                            z: 1
                            visible: descClip.overflows && !root.expanded
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 24
                            gradient: Gradient {
                                GradientStop { position: 0; color: "transparent" }
                                GradientStop { position: 1; color: Theme.elevate3 }
                            }
                        }

                        ModDescription {
                            id: descText
                            objectName: "descText"
                            width: parent.width
                            description: root.descriptionText
                            onLinkActivated: link => Qt.openUrlExternally(link)
                        }
                    }
                    Text {
                        visible: descClip.overflows
                        text: root.expanded ? "Show less" : "Show more"
                        color: Theme.primary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm

                        TapHandler {
                            onTapped: {
                                if (root.controller) {
                                    root.controller.toggleDescExpanded()
                                } else {
                                    root.descExpanded = !root.descExpanded
                                    root.descToggled(root.descExpanded)
                                }
                            }
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }

                // Startup impact.
                Card {
                    id: startupCard
                    readonly property bool ready: root.startupReadyValue && root.startupData.available

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        CardLabel { text: "Startup impact" }
                        Text {
                            visible: startupCard.ready
                            text: "Full breakdown \u203A"
                            color: startupHover.hovered ? Theme.primaryHover : Theme.primary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !startupCard.ready
                        text: !root.startupReadyValue ? "Loading\u2026" : (root.startupData.message || "")
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeMd
                        wrapMode: Text.WordWrap
                    }

                    ColumnLayout {
                        visible: startupCard.ready
                        Layout.fillWidth: true
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                text: startupCard.ready ? root.startupData.own : ""
                                color: startupCard.ready ? root.startupData.color : Theme.textMain
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeXl
                                font.weight: Font.Bold
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: startupCard.ready ? root.startupData.rank : ""
                                color: Theme.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeSm
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: startupCard.ready && root.startupData.estimated
                                ? "Estimated extra game load time if you activate this mod"
                                : "Extra game load time caused by this mod"
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                            wrapMode: Text.WordWrap
                        }

                        Repeater {
                            model: startupCard.ready ? root.startupData.rows : []

                            delegate: ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3

                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.label
                                        elide: Text.ElideRight
                                        color: Theme.textMuted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSizeSm
                                    }
                                    Text {
                                        text: modelData.value
                                        color: Theme.textMain
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSizeSm
                                    }
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    height: 4
                                    radius: 2
                                    color: Theme.elevate4

                                    Rectangle {
                                        width: parent.width * modelData.fraction
                                        height: parent.height
                                        radius: 2
                                        color: root.startupData.color
                                    }
                                }
                            }
                        }
                    }

                    HoverHandler {
                        id: startupHover
                        enabled: startupCard.ready
                        cursorShape: Qt.PointingHandCursor
                    }
                    TapHandler {
                        enabled: startupCard.ready
                        onTapped: {
                            if (root.controller)
                                root.controller.openStartupImpact()
                            else
                                root.openStartupDetails()
                        }
                    }
                }

                // Details.
                Card {
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        CardLabel { text: "Details" }
                        IconAction {
                            visible: root.hasInfo && root.infoData.canOpenFolder
                            iconName: "folder"
                            tooltip: "Open mod folder"
                            onClicked: root.openFolderAction()
                        }
                        IconAction {
                            visible: root.hasInfo && root.infoData.url.length > 0
                            iconName: "link"
                            tooltip: root.hasInfo ? "Open mod URL: " + root.infoData.url : "Open mod URL"
                            onClicked: root.controller ? root.controller.openUrl() : root.openUrl()
                        }
                    }

                    Repeater {
                        model: root.hasInfo ? root.infoData.details : []

                        delegate: RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Text {
                                Layout.preferredWidth: 80
                                Layout.alignment: Qt.AlignTop
                                text: modelData.label
                                color: Theme.textDim
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeSm
                            }
                            Text {
                                Layout.fillWidth: true
                                text: modelData.value
                                color: Theme.textMain
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeMd
                                wrapMode: Text.WrapAnywhere
                            }
                            IconAction {
                                visible: modelData.copy === true
                                iconName: "copy"
                                tooltip: "Copy"
                                onClicked: root.controller
                                    ? root.controller.copyText(modelData.value)
                                    : root.copyText(modelData.value)
                            }
                        }
                    }
                }
            }
        }
    }
}
