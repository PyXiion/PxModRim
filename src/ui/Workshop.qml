import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

Rectangle {
    id: root
    color: Theme.elevate0

    property var viewController: null
    readonly property var panelObj: viewController
        ? viewController
        : (typeof workshopPanel !== "undefined" ? workshopPanel : null)
    readonly property var modsObj: viewController
        ? viewController.catalogMods
        : (typeof catalogMods !== "undefined" ? catalogMods : null)
    readonly property var collectionsObj: viewController
        ? viewController.catalogCollections
        : (typeof catalogCollections !== "undefined" ? catalogCollections : null)
    readonly property var membersObj: viewController
        ? viewController.catalogMembers
        : (typeof catalogMembers !== "undefined" ? catalogMembers : null)

    readonly property var detail: root.panelObj ? root.panelObj.detail : ({})

    function applyFilters() {
        if (!root.panelObj) return
        root.panelObj.filter(search.text.trim(), version.currentIndex === 0 ? "" : version.currentText,
            source.currentValue, sort.currentValue, tag.selectedTag)
    }

    component Copy: Text {
        textFormat: Text.PlainText
        color: Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeMd
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    component Heading: Copy {
        color: Theme.textMain
        font.pixelSize: Theme.fontSizeLg
        font.bold: true
    }
    component ThumbsUp: Image {
        width: 16; height: 16
        sourceSize.width: 16; sourceSize.height: 16
        source: "image://icons/thumbs-up?color=" + encodeURIComponent(Theme.textMuted)
    }
    component CardGrid: GridView {
        required property int minCellWidth
        property int columns: Math.max(1, Math.floor(width / minCellWidth))
        cellWidth: width / columns
        clip: true
    }
    component InlineGrid: CardGrid {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.ceil(count / columns) * cellHeight
        interactive: false
    }
    component CatalogGrid: InlineGrid {
        property var panelObj: null
        minCellWidth: 230
        cellHeight: 312
        delegate: CatalogCard {
            viewController: panelObj
            width: GridView.view ? GridView.view.cellWidth - 12 : 0
            height: GridView.view ? GridView.view.cellHeight - 12 : 0
        }
    }
    component CollectionGrid: InlineGrid {
        property var panelObj: null
        minCellWidth: 400
        cellHeight: 162
        delegate: CollectionBanner {
            viewController: panelObj
            width: GridView.view ? GridView.view.cellWidth - 12 : 0
            height: GridView.view ? GridView.view.cellHeight - 12 : 0
        }
    }
    component ListingHeader: Item {
        property var panelObj: null
        height: pageHeading.implicitHeight + 16
        Heading { id: pageHeading; width: parent.width; text: panelObj ? panelObj.tab : "" }
    }
    component ListingFooter: ColumnLayout {
        required property var listing
        property var panelObj: null
        height: implicitHeight
        spacing: 12
        Copy {
            visible: panelObj && listing
                     ? !panelObj.busy && !panelObj.error && listing.count === 0
                     : false
            text: panelObj
                ? (panelObj.tab === "Installed" ? "No installed Workshop mods were found."
                    : panelObj.tab === "Favourites" ? (panelObj.searchQuery ? "No favourite matches this search." : "No favourites yet. Star a collection to keep it here.")
                    : "No matching items. Try another search or filter.")
                : ""
        }
        PxButton {
            Layout.alignment: Qt.AlignHCenter
            text: "Load more"
            visible: listing ? listing.hasMore : false
            enabled: panelObj ? !panelObj.busy : false
            onClicked: if (panelObj) panelObj.loadMore()
        }
        Item { implicitHeight: 12 }
    }
    component ListingGrid: CardGrid {
        id: grid
        property var listing
        property var panelObj: null
        Layout.fillWidth: true
        Layout.fillHeight: true
        ScrollBar.vertical: PxScrollBar {}
        header: ListingHeader { width: grid.width; panelObj: grid.panelObj }
        footer: ListingFooter { width: grid.width; listing: grid.listing; panelObj: grid.panelObj }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                spacing: 2
                Heading { text: "Workshop" }
                Copy { text: "Mods & collections for RimWorld" }
            }
            PxTextField {
                id: search
                Layout.fillWidth: true
                Layout.maximumWidth: 540
                placeholderText: "Search mods or collections…"
                Accessible.name: "Search Workshop"
                maximumLength: 200
                enabled: root.panelObj ? root.panelObj.configured : false
                onAccepted: root.applyFilters()
            }
            PxButton { text: "Search"; variant: "primary"; enabled: root.panelObj ? root.panelObj.configured : false; onClicked: root.applyFilters() }
            PxProgressBar {
                Layout.preferredWidth: 48
                Layout.alignment: Qt.AlignVCenter
                thickness: 3
                indeterminate: true
                opacity: root.panelObj ? (root.panelObj.busy || root.panelObj.planning ? 1 : 0) : 0
                Accessible.name: "Loading"
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: ["Discover", "Mods", "Collections", "Favourites", "Installed"]
                    Item {
                        id: tabItem
                        required property string modelData
                        readonly property bool current: root.panelObj ? root.panelObj.tab === modelData : false
                        activeFocusOnTab: true
                        Keys.onReturnPressed: if (root.panelObj) root.panelObj.selectTab(modelData)
                        Keys.onSpacePressed: if (root.panelObj) root.panelObj.selectTab(modelData)
                        Rectangle {
                            anchors.fill: parent
                            visible: tabItem.activeFocus
                            color: "transparent"
                            border.color: Theme.primary
                            radius: Theme.radiusSm
                        }
                        implicitWidth: tabLabel.implicitWidth + 32
                        implicitHeight: 36
                        Text {
                            id: tabLabel
                            anchors.centerIn: parent
                            text: tabItem.modelData
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeMd
                            font.weight: tabItem.current ? Font.DemiBold : Font.Medium
                            color: tabItem.current ? Theme.primary : tabHover.hovered ? Theme.textMain : Theme.textMuted
                        }
                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 2
                            color: tabItem.current ? Theme.primary : "transparent"
                        }
                        HoverHandler { id: tabHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: if (root.panelObj) root.panelObj.selectTab(tabItem.modelData) }
                        Accessible.role: Accessible.PageTab
                        Accessible.name: modelData
                        Accessible.selected: current
                        Accessible.onPressAction: if (root.panelObj) root.panelObj.selectTab(modelData)
                    }
                }
                Item { Layout.fillWidth: true }
                PxButton {
                    visible: root.panelObj ? root.panelObj.tab === "Installed" : false
                    text: "Update all (" + (root.panelObj ? root.panelObj.updateCount : 0) + ")"
                    variant: "warning"
                    enabled: root.panelObj ? root.panelObj.updateCount > 0 && !root.panelObj.planning : false
                    onClicked: if (root.panelObj) root.panelObj.updateAll()
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.panelObj ? root.panelObj.configured && !root.panelObj.hasDetail && (root.panelObj.tab === "Mods" || root.panelObj.tab === "Collections") : false
            Copy { Layout.fillWidth: false; text: "Game version" }
            PxComboBox {
                id: version
                model: root.panelObj ? root.panelObj.versionOptions : []
                Accessible.name: "Game version filter"
                Component.onCompleted: if (root.panelObj) currentIndex = Math.max(0, model.indexOf(root.panelObj.gameVersion))
                onActivated: root.applyFilters()
            }
            PxComboBox {
                id: source
                visible: root.panelObj ? root.panelObj.tab === "Collections" : false
                textRole: "text"
                valueRole: "value"
                model: [ {text: "All sources", value: "all"}, {text: "Steam collections", value: "steam"}, {text: "PxModRim picks", value: "picked"} ]
                Accessible.name: "Collection source"
                onActivated: root.applyFilters()
            }
            TagPicker {
                id: tag
                Layout.fillWidth: true
                Layout.maximumWidth: 230
                options: root.panelObj ? root.panelObj.tagOptions : []
                onSelectedTagChanged: root.applyFilters()
            }
            Item { Layout.fillWidth: true }
            PxComboBox {
                id: sort
                textRole: "text"
                valueRole: "value"
                model: [ {text: "Popular", value: "popular"}, {text: "Recently updated", value: "updated"}, {text: "Newest", value: "newest"}, {text: "Trending", value: "trending"}, {text: "Relevance", value: "relevance"} ]
                Accessible.name: "Catalog sort order"
                onActivated: root.applyFilters()
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: errorRow.implicitHeight + 24
            visible: root.panelObj ? root.panelObj.error.length > 0 : false
            color: Theme.elevate2
            radius: Theme.radiusMd
            RowLayout {
                id: errorRow
                anchors.fill: parent
                anchors.margins: 12
                Copy { text: root.panelObj ? root.panelObj.error : ""; color: Theme.danger }
                PxButton { text: "Retry"; enabled: root.panelObj ? !root.panelObj.busy : false; onClicked: if (root.panelObj) root.panelObj.retry() }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: noticeColumn.implicitHeight + 24
            visible: root.panelObj ? root.panelObj.notice.length > 0 : false
            color: Theme.elevate2
            radius: Theme.radiusMd
            ColumnLayout {
                id: noticeColumn
                anchors.fill: parent
                anchors.margins: 12
                Copy { text: root.panelObj ? root.panelObj.notice : ""; color: root.panelObj && root.panelObj.pendingPlan ? Theme.warning : Theme.textMuted }
                RowLayout {
                    visible: root.panelObj ? root.panelObj.pendingPlan : false
                    PxButton { text: "Download available mods"; enabled: root.panelObj ? root.panelObj.canDownloadAvailable : false; onClicked: if (root.panelObj) root.panelObj.downloadAvailable() }
                    PxButton { text: "Cancel"; variant: "ghost"; onClicked: if (root.panelObj) root.panelObj.dismissPlan() }
                }
            }
        }
        ScrollView {
            id: contentScroll
            objectName: "discoverScroll"
            visible: root.panelObj ? !root.panelObj.hasDetail && (!root.panelObj.configured || root.panelObj.tab === "Discover") : false
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth - Theme.scrollbarWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical: PxScrollBar {
                x: contentScroll.mirrored ? 0 : contentScroll.width - width
                y: contentScroll.topPadding
                height: contentScroll.availableHeight
            }
            ColumnLayout {
                width: contentScroll.availableWidth
                spacing: 16
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.panelObj ? !root.panelObj.configured : false
                    Heading { text: "Workshop catalog is disabled" }
                    Copy { text: "Set a Workshop catalog URL in Settings to browse and download mods." }
                    PxButton { text: "Open Settings"; onClicked: if (root.panelObj) root.panelObj.openSettings() }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.panelObj ? root.panelObj.configured : false
                    Heading { text: "Discover your next colony" }
                    Copy { text: "Explore Steam mods and collections alongside PxModRim picks. Downloads include required dependencies, without activating mods." }
                    RowLayout {
                        Heading { text: "Collections" }
                        PxButton { text: "Browse all"; variant: "ghost"; onClicked: if (root.panelObj) root.panelObj.selectTab("Collections") }
                    }
                    CollectionGrid {
                        panelObj: root.panelObj
                        model: visible ? collectionsObj : null
                    }
                    RowLayout {
                        Heading { text: "Popular mods" }
                        PxButton { text: "Browse all"; variant: "ghost"; onClicked: if (root.panelObj) root.panelObj.selectTab("Mods") }
                    }
                    CatalogGrid {
                        panelObj: root.panelObj
                        model: visible ? modsObj : null
                    }
                }
            }
        }
        ListingGrid {
            objectName: "listingScroll"
            panelObj: root.panelObj
            readonly property bool listingTab: root.panelObj ? root.panelObj.configured && root.panelObj.tab === "Mods" : false
            visible: root.panelObj ? !root.panelObj.hasDetail && listingTab : false
            minCellWidth: 230
            cellHeight: 312
            model: listingTab ? modsObj : null
            listing: modsObj
            delegate: CatalogCard {
                viewController: root.panelObj
                width: GridView.view ? GridView.view.cellWidth - 12 : 0
                height: GridView.view ? GridView.view.cellHeight - 12 : 0
            }
        }
        ListingGrid {
            objectName: "collectionsScroll"
            panelObj: root.panelObj
            readonly property bool listingTab: root.panelObj ? root.panelObj.configured && (root.panelObj.tab === "Collections" || root.panelObj.tab === "Favourites") : false
            visible: root.panelObj ? !root.panelObj.hasDetail && listingTab : false
            minCellWidth: 400
            cellHeight: 162
            model: listingTab ? collectionsObj : null
            listing: collectionsObj
            delegate: CollectionBanner {
                viewController: root.panelObj
                width: GridView.view ? GridView.view.cellWidth - 12 : 0
                height: GridView.view ? GridView.view.cellHeight - 12 : 0
            }
        }
        ListingGrid {
            objectName: "installedScroll"
            panelObj: root.panelObj
            readonly property bool active: root.panelObj ? root.panelObj.configured && root.panelObj.tab === "Installed" : false
            visible: root.panelObj ? !root.panelObj.hasDetail && active : false
            minCellWidth: 340
            cellHeight: 62
            model: active ? modsObj : null
            listing: modsObj
            delegate: ModRow {
                viewController: root.panelObj
                width: GridView.view ? GridView.view.cellWidth - 8 : 0
                height: GridView.view ? GridView.view.cellHeight - 8 : 0
            }
        }
        ScrollView {
            id: detailScroll
            objectName: "detailScroll"
            visible: root.panelObj ? root.panelObj.hasDetail : false
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth - Theme.scrollbarWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical: PxScrollBar {
                x: detailScroll.mirrored ? 0 : detailScroll.width - width
                y: detailScroll.topPadding
                height: detailScroll.availableHeight
            }
            function jumpToMembers() {
                const flickable = contentItem
                const target = membersHeading.mapToItem(flickable.contentItem, 0, 0).y
                flickable.contentY = Math.max(0, Math.min(target, flickable.contentHeight - flickable.height))
            }
            ColumnLayout {
                width: detailScroll.availableWidth
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 1200
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.panelObj ? root.panelObj.configured && root.panelObj.hasDetail : false
                    spacing: 16
                    PxButton {
                        text: root.panelObj ? root.panelObj.backLabel : ""
                        iconName: "chevron-left"
                        Accessible.description: "Return to the previous page, keeping the listing's scroll position and filters"
                        onClicked: if (root.panelObj) root.panelObj.back()
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 3
                            Layout.alignment: Qt.AlignTop
                            Layout.preferredHeight: Math.max(220, Math.min(340, width * 0.5))
                            color: Theme.elevate2
                            border.color: Theme.border
                            radius: Theme.radiusMd
                            clip: true
                            CatalogImage {
                                id: detailImage
                                anchors.fill: parent
                                previewUrl: root.detail.previewUrl || ""
                                widthStep: 128
                                heightStep: 64
                                fillMode: Image.PreserveAspectFit
                            }
                            Grid {
                                id: detailCollage
                                anchors.fill: parent
                                visible: !root.detail.previewUrl && (root.detail.collage || []).length > 0
                                columns: (root.detail.collage || []).length === 1 ? 1 : 2
                                readonly property int rowCount: (root.detail.collage || []).length > 2 ? 2 : 1
                                Repeater {
                                    model: detailCollage.visible ? root.detail.collage : []
                                    CatalogImage {
                                        required property string modelData
                                        width: detailCollage.width / detailCollage.columns
                                        height: detailCollage.height / detailCollage.rowCount
                                        previewUrl: modelData
                                    }
                                }
                            }
                            Image {
                                anchors.centerIn: parent
                                width: 48
                                height: 48
                                visible: detailImage.status !== Image.Ready && !detailCollage.visible
                                source: "image://icons/grid?color=" + encodeURIComponent(Theme.textDim)
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 2
                            Layout.alignment: Qt.AlignTop
                            spacing: 10
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                PxBadge { text: (root.detail.sourceLabel || "").toUpperCase(); textColor: Theme.textMuted }
                                PxBadge { visible: root.detail.state !== "missing"; text: "INSTALLED"; textColor: Theme.success }
                                PxBadge { visible: root.detail.state === "outdated"; text: "UPDATE AVAILABLE" }
                                PxBadge { visible: !!root.detail.incompatible; text: "INCOMPATIBLE"; textColor: Theme.warning }
                            }
                            Heading { Layout.fillWidth: true; text: root.detail.title || ""; font.pixelSize: 26; wrapMode: Text.Wrap }
                            Copy { text: "by " + (root.detail.author || "") }
                            Copy {
                                objectName: "detailTags"
                                Layout.fillWidth: true
                                text: [root.detail.tags, root.detail.versions === "Not specified" ? "" : root.detail.versions].filter(s => !!s).join(" · ")
                                visible: !!text
                            }
                            Copy { Layout.fillWidth: true; visible: !!root.detail.incompatible; text: "Does not list your game version."; color: Theme.warning }
                            Copy { Layout.fillWidth: true; visible: !!root.detail.warning; text: root.detail.warning || ""; color: Theme.warning }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                PxButton {
                                    readonly property bool pack: root.detail.kind === "collection"
                                    visible: root.detail.state !== "missing"
                                    text: (root.detail.active ? "Deactivate" : "Activate") + (pack ? " all" : "")
                                    variant: root.detail.active ? "danger" : "success"
                                    onClicked: if (root.panelObj) { if (pack) root.panelObj.toggleCollection(); else root.panelObj.toggleActivation(root.detail.itemId) }
                                }
                                PxButton {
                                    visible: root.detail.kind === "collection" && root.detail.state === "installed"
                                    text: "Activate only this pack"
                                    variant: "warning"
                                    tooltip: "Activate this collection and its dependencies, deactivate every other Workshop mod"
                                    onClicked: if (root.panelObj) root.panelObj.activateOnlyCollection()
                                }
                                PxButton {
                                    visible: root.detail.state !== "installed"
                                    text: root.detail.actionLabel || "Download"
                                    variant: root.detail.state === "outdated" ? "warning" : "primary"
                                    enabled: root.detail.state !== "installed" && !root.detail.queued
                                    onClicked: if (root.panelObj) root.panelObj.downloadItem(root.detail.itemId, root.detail.kind)
                                }
                                PxButton { visible: !!root.detail.workshopUrl; text: "View on Steam"; variant: "ghost"; onClicked: if (root.panelObj) root.panelObj.openLink(root.detail.workshopUrl) }
                                PxButton {
                                    objectName: "detailFavourite"
                                    visible: root.detail.kind === "collection"
                                    text: root.detail.favourite ? "Favourited" : "Favourite"
                                    variant: "ghost"
                                    iconName: root.detail.favourite ? "star-filled" : "star"
                                    iconColor: root.detail.favourite ? Theme.warning : "transparent"
                                    onClicked: if (root.panelObj) root.panelObj.toggleFavourite(root.detail.itemId)
                                }
                            }
                            Copy { Layout.fillWidth: true; text: "Local mods · downloading does not enable or subscribe." }
                            RowLayout {
                                visible: root.detail.kind === "mod"
                                spacing: 8
                                ThumbsUp {}
                                Copy { Layout.fillWidth: false; text: root.detail.votes || "Unrated" }
                                Copy { Layout.fillWidth: false; text: (root.detail.fileSize || "Unknown") }
                            }
                            RowLayout {
                                visible: root.detail.kind === "collection"
                                spacing: 8
                                Copy { Layout.fillWidth: false; text: root.detail.memberCount + " mods" }
                                Copy { Layout.fillWidth: false; visible: root.detail.fileSize !== "Unknown"; text: "· " + root.detail.fileSize + " total" }
                            }
                            RowLayout {
                                visible: !!root.detail.votesUp
                                spacing: 8
                                ThumbsUp {}
                                Copy { Layout.fillWidth: false; text: root.detail.votesUp || ""; Accessible.name: text + " positive votes" }
                                ThumbsUp { rotation: 180 }
                                Copy { Layout.fillWidth: false; text: root.detail.votesDown || ""; Accessible.name: text + " negative votes" }
                            }
                        }
                    }
                    GridLayout {
                        id: detailBody
                        readonly property bool pack: root.detail.kind === "collection"
                        Layout.fillWidth: true
                        columns: pack ? 1 : 2
                        columnSpacing: 16
                        rowSpacing: 16
                        ColumnLayout {
                            id: descColumn
                            objectName: "detailDescription"
                            Layout.row: 0
                            Layout.column: 0
                            Layout.fillWidth: true
                            Layout.preferredWidth: 3
                            Layout.alignment: Qt.AlignTop
                            spacing: 10
                            readonly property bool tall: descriptionText.implicitHeight > detailScroll.availableHeight
                            RowLayout {
                                Layout.fillWidth: true
                                Heading { text: "Description" }
                                PxButton {
                                    objectName: "jumpToMembers"
                                    visible: descColumn.tall && (membersObj ? membersObj.count : 0) > 0
                                    text: detailBody.pack ? "Jump to mods" : "Jump to required mods"
                                    variant: "ghost"
                                    font.pixelSize: Theme.fontSizeSm
                                    onClicked: detailScroll.jumpToMembers()
                                }
                            }
                            ModDescription {
                                id: descriptionText
                                Layout.fillWidth: true
                                description: root.detail.description || ""
                                onLinkActivated: link => { if (root.panelObj) root.panelObj.openLink(link) }
                            }
                        }
                        ColumnLayout {
                            objectName: "detailMembers"
                            Layout.row: detailBody.pack ? 1 : 0
                            Layout.column: detailBody.pack ? 0 : 1
                            Layout.fillWidth: true
                            Layout.preferredWidth: 2
                            Layout.alignment: Qt.AlignTop
                            spacing: 8
                            RowLayout {
                                id: membersHeading
                                objectName: "membersHeading"
                                Layout.fillWidth: true
                                Heading { text: (detailBody.pack ? "Collection members · " : "Required mods · ") + (membersObj ? membersObj.count : 0) }
                                PxButton {
                                    objectName: "detailBackToTop"
                                    visible: detailScroll.contentItem.contentY > 0
                                    text: "Back to top"
                                    variant: "ghost"
                                    font.pixelSize: Theme.fontSizeSm
                                    onClicked: detailScroll.contentItem.contentY = 0
                                }
                            }
                            Copy { visible: (membersObj ? membersObj.count : 0) === 0; text: "None listed." }
                            GridLayout {
                                objectName: "membersGrid"
                                Layout.fillWidth: true
                                columns: detailBody.pack ? Math.max(1, Math.floor(Math.min(1200, detailScroll.availableWidth) / 340)) : 1
                                columnSpacing: 8
                                rowSpacing: 8
                                Repeater {
                                    model: membersObj ? membersObj : null
                                    ModRow {
                                        viewController: root.panelObj
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        Layout.preferredHeight: 54
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Component.onCompleted: if (root.panelObj) root.panelObj.refresh()
}
