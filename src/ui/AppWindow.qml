import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PxModRim

// Single frameless root window of the pure-QML shell. The QObject
// AppController owns state and intents; this file only renders the chrome,
// routes resize/drag gestures to the platform, and hosts the modal dialogs.
ApplicationWindow {
    id: window

    property var controller: typeof appController !== "undefined"
                             ? appController : null
    property bool allowClose: false
    property bool manualResize: false
    property int resizeEdges: 0
    property point resizeStart: Qt.point(0, 0)
    property rect resizeStartRect: Qt.rect(0, 0, 0, 0)
    readonly property bool modalOpen: settingsDialog.opened
                                      || confirmDialog.opened
                                      || aboutDialog.opened
                                      || shortcutsDialog.opened
                                      || updateDialog.opened
                                      || uploadReportDialog.opened

    visible: true
    title: "PxModRim"
    color: Theme.elevate0
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowMinimizeButtonHint
           | Qt.WindowMaximizeButtonHint | Qt.WindowCloseButtonHint
    minimumWidth: 900
    minimumHeight: 560
    x: controller ? controller.initialX : 100
    y: controller ? controller.initialY : 100
    width: controller ? controller.initialWidth : 1400
    height: controller ? controller.initialHeight : 850

    // ── Resize gestures ──────────────────────────────
    function beginResize(edges, globalPoint) {
        if (visibility === Window.Maximized || visibility === Window.FullScreen)
            return
        resizeEdges = edges
        resizeStart = globalPoint
        resizeStartRect = Qt.rect(x, y, width, height)
        // macOS has no system resize; QWindow::startSystemResize returns false
        // there, so the manual geometry path below takes over.
        manualResize = !startSystemResize(edges)
    }

    function continueResize(globalPoint) {
        if (resizeEdges === 0 || !manualResize)
            return
        const dx = globalPoint.x - resizeStart.x
        const dy = globalPoint.y - resizeStart.y
        let nx = resizeStartRect.x
        let ny = resizeStartRect.y
        let nw = resizeStartRect.width
        let nh = resizeStartRect.height

        if (resizeEdges & Qt.LeftEdge) {
            nx += dx
            nw -= dx
        }
        if (resizeEdges & Qt.RightEdge)
            nw += dx
        if (resizeEdges & Qt.TopEdge) {
            ny += dy
            nh -= dy
        }
        if (resizeEdges & Qt.BottomEdge)
            nh += dy

        if (nw < minimumWidth) {
            if (resizeEdges & Qt.LeftEdge)
                nx = resizeStartRect.x + resizeStartRect.width - minimumWidth
            nw = minimumWidth
        }
        if (nh < minimumHeight) {
            if (resizeEdges & Qt.TopEdge)
                ny = resizeStartRect.y + resizeStartRect.height - minimumHeight
            nh = minimumHeight
        }

        x = Math.round(nx)
        y = Math.round(ny)
        width = Math.round(nw)
        height = Math.round(nh)
    }

    function endResize() {
        resizeEdges = 0
        manualResize = false
    }

    Component.onCompleted: {
        if (controller) {
            controller.start()
            if (controller.initialMaximized)
                showMaximized()
            controller.maximized = visibility === Window.Maximized
        }
    }

    onVisibilityChanged: {
        if (controller)
            controller.maximized = visibility === Window.Maximized
    }

    onModalOpenChanged: if (controller) controller.setModalOpen(modalOpen)

    onClosing: function(close) {
        if (allowClose) {
            if (controller
                    && (visibility === Window.Windowed
                        || visibility === Window.Maximized)) {
                controller.saveWindowGeometry(x, y, width, height,
                                              visibility === Window.Maximized)
            }
            return
        }
        if (!controller) {
            allowClose = true
            return
        }
        close.accepted = false
        controller.requestClose()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        MenuBarStrip {
            id: menuBar
            Layout.fillWidth: true
            visible: window.controller ? window.controller.menuBarVisible : false
            controller: window.controller
        }

        Header {
            id: header
            z: 5
            Layout.fillWidth: true
            controller: window.controller
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            IconRail {
                id: rail
                Layout.fillHeight: true
                Layout.preferredWidth: window.controller && window.controller.railCollapsed
                                        ? 52 : 180
                showCollapseToggle: true
                tabs: window.controller ? window.controller.railTabs : []
                helpEntries: window.controller ? window.controller.railHelpEntries : []
                currentIndex: window.controller ? window.controller.currentViewIndex : 0
                onTabSelected: index => {
                    if (window.controller)
                        window.controller.activateView(index)
                }
                onTabHovered: index => {
                    if (window.controller)
                        window.controller.hoverView(index)
                }
                onSettingsRequested: if (window.controller)
                                         window.controller.openSettings()
                onCollapseToggleRequested: if (window.controller)
                                               window.controller.setRailCollapsed(!window.controller.railCollapsed)
                onHelpActionRequested: id => {
                    if (window.controller)
                        window.controller.runHelpAction(id)
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: Theme.border
            }

            // Loaders stay alive once visited, so switching views keeps their
            // state; only the active one is visible.
            Item {
                id: viewHost
                Layout.fillWidth: true
                Layout.fillHeight: true

                Repeater {
                    id: viewRepeater
                    objectName: "viewRepeater"
                    model: window.controller ? window.controller.railTabs.length : 0

                    Loader {
                        id: viewLoader
                        objectName: "viewLoader_" + viewIndex
                        anchors.fill: parent
                        property int viewIndex: index
                        property bool loaded: false
                        readonly property bool current:
                            viewIndex === (window.controller
                                           ? window.controller.currentViewIndex : 0)
                        visible: current

                        function loadView() {
                            if (loaded || !window.controller)
                                return
                            loaded = true
                            setSource(window.controller.viewSource(viewIndex),
                                      { viewController: window.controller.viewController(viewIndex) })
                        }

                        Component.onCompleted: {
                            if (current)
                                loadView()
                        }

                        onCurrentChanged: {
                            if (current)
                                loadView()
                        }
                    }
                }
            }
        }

        StatusBar {
            id: statusBar
            Layout.fillWidth: true
            controller: window.controller
        }
    }

    ToastOverlay {
        id: toasts
        z: 100
        anchors.right: parent.right
        anchors.bottom: statusBar.top
        anchors.margins: 12
        model: window.controller ? window.controller.toasts : null
    }

    // ── Window resize edges ──────────────────────────
    component ResizeHandle: MouseArea {
        id: handle

        property int edges: 0
        readonly property bool diagonal:
            (edges & Qt.LeftEdge || edges & Qt.RightEdge) &&
            (edges & Qt.TopEdge || edges & Qt.BottomEdge)

        acceptedButtons: Qt.LeftButton
        enabled: window.visibility !== Window.Maximized
                 && window.visibility !== Window.FullScreen
        width: 6
        height: 6
        cursorShape: diagonal
                     ? (Boolean(edges & Qt.LeftEdge) === Boolean(edges & Qt.TopEdge)
                        ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor)
                     : (edges & Qt.LeftEdge || edges & Qt.RightEdge)
                       ? Qt.SizeHorCursor : Qt.SizeVerCursor

        onPressed: window.beginResize(edges, mapToGlobal(mouseX, mouseY))
        onPositionChanged: {
            if (pressed)
                window.continueResize(mapToGlobal(mouseX, mouseY))
        }
        onReleased: window.endResize()
        onCanceled: window.endResize()
    }

    ResizeHandle {
        objectName: "resizeTopLeft"
        z: 1000
        edges: Qt.LeftEdge | Qt.TopEdge
        x: 0
        y: 0
    }

    ResizeHandle {
        z: 1000
        edges: Qt.TopEdge
        x: 6
        y: 0
        width: Math.max(window.width - 12, 0)
        height: 3
    }

    ResizeHandle {
        objectName: "resizeTopRight"
        z: 1000
        edges: Qt.RightEdge | Qt.TopEdge
        x: window.width - 6
        y: 0
    }

    ResizeHandle {
        z: 1000
        edges: Qt.LeftEdge
        x: 0
        y: 6
        width: 3
        height: Math.max(window.height - 12, 0)
    }

    ResizeHandle {
        z: 1000
        edges: Qt.RightEdge
        x: window.width - 3
        y: 6
        width: 3
        height: Math.max(window.height - 12, 0)
    }

    ResizeHandle {
        objectName: "resizeBottomLeft"
        z: 1000
        edges: Qt.LeftEdge | Qt.BottomEdge
        x: 0
        y: window.height - 6
    }

    ResizeHandle {
        z: 1000
        edges: Qt.BottomEdge
        x: 6
        y: window.height - 3
        width: Math.max(window.width - 12, 0)
        height: 3
    }

    ResizeHandle {
        objectName: "resizeBottomRight"
        z: 1000
        edges: Qt.RightEdge | Qt.BottomEdge
        x: window.width - 6
        y: window.height - 6
    }

    // ── Shortcuts ────────────────────────────────────
    Shortcut {
        sequence: "Ctrl+S"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.save()
    }
    Shortcut {
        sequence: "Ctrl+,"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.openSettings()
    }
    Shortcut {
        sequence: "Ctrl+Q"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.requestClose()
    }
    Shortcut {
        sequence: "Ctrl+F"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.focusSearch()
    }
    Shortcut {
        sequence: "Ctrl+Tab"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.nextView()
    }
    Shortcut {
        sequence: "Ctrl+Shift+Tab"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.previousView()
    }
    Shortcut {
        sequence: "F5"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.refresh()
    }
    Shortcut {
        sequence: "Ctrl+Shift+R"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.fullRescan()
    }
    Shortcut {
        sequence: "F11"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.toggleFullscreen()
    }
    Shortcut {
        sequence: "F1"
        enabled: !window.modalOpen
        onActivated: if (window.controller) window.controller.openAbout()
    }
    Shortcut { sequence: "Ctrl+1"; enabled: !window.modalOpen; onActivated: if (window.controller) window.controller.activateView(0) }
    Shortcut { sequence: "Ctrl+2"; enabled: !window.modalOpen; onActivated: if (window.controller) window.controller.activateView(1) }
    Shortcut { sequence: "Ctrl+3"; enabled: !window.modalOpen; onActivated: if (window.controller) window.controller.activateView(2) }
    Shortcut { sequence: "Ctrl+4"; enabled: !window.modalOpen; onActivated: if (window.controller) window.controller.activateView(3) }
    Shortcut { sequence: "Ctrl+5"; enabled: !window.modalOpen; onActivated: if (window.controller) window.controller.activateView(4) }
    Shortcut { sequence: "Ctrl+6"; enabled: !window.modalOpen; onActivated: if (window.controller) window.controller.activateView(5) }
    Shortcut { sequence: "Ctrl+7"; enabled: !window.modalOpen; onActivated: if (window.controller) window.controller.activateView(6) }
    Shortcut { sequence: "Ctrl+8"; enabled: !window.modalOpen; onActivated: if (window.controller) window.controller.activateView(7) }
    Shortcut { sequence: "Ctrl+9"; enabled: !window.modalOpen; onActivated: if (window.controller) window.controller.activateView(8) }

    // ── Controller intents ───────────────────────────
    Connections {
        target: window.controller
        ignoreUnknownSignals: true

        function onCloseAccepted() {
            window.allowClose = true
            Qt.callLater(function() {
                window.close()
                if (window.controller)
                    window.controller.finishClose()
            })
        }

        function onMinimizeRequested() {
            window.showMinimized()
        }

        function onMaximizeToggleRequested() {
            if (window.visibility === Window.Maximized)
                window.showNormal()
            else
                window.showMaximized()
        }

        function onRestoreWindowRequested() {
            window.showNormal()
            window.requestActivate()
        }

        function onDragStartRequested() {
            window.startSystemMove()
        }

        function onToggleFullscreenRequested() {
            if (window.visibility === Window.FullScreen)
                window.showNormal()
            else
                window.showFullScreen()
        }

        function onViewChanged(index) {
            const loader = viewRepeater.itemAt(index)
            if (loader)
                loader.loadView()
        }

        function onSettingsRequested() {
            settingsDialog.open()
        }

        function onSettingsCloseRequested() {
            settingsDialog.close()
        }

        function onAboutRequested() {
            aboutDialog.open()
        }

        function onShortcutsRequested() {
            shortcutsDialog.rows = window.controller.shortcutRows
            shortcutsDialog.open()
        }

        function onUploadReportRequested() {
            uploadReportDialog.open()
        }

        function onUpdateRequested() {
            updateDialog.open()
        }

        function onConfirmRequested() {
            confirmDialog.openPrompt(window.controller.confirmOptions)
        }
    }

    // ── Modals ───────────────────────────────────────
    SettingsDialog {
        id: settingsDialog
        controller: window.controller ? window.controller.settingsController : null
    }

    ConfirmDialog {
        id: confirmDialog

        onConfirmed: dontAskAgain => {
            if (window.controller)
                window.controller.resolveConfirm(1, dontAskAgain)
        }
        onRejected: if (window.controller) window.controller.resolveConfirm(0, false)
        onExtraChosen: if (window.controller) window.controller.resolveConfirm(2, false)
    }

    AboutDialog {
        id: aboutDialog
    }

    ShortcutsDialog {
        id: shortcutsDialog
        rows: []
    }

    UpdateDialog {
        id: updateDialog
        releaseTag: window.controller && window.controller.updateInfo.releaseTag
                    ? window.controller.updateInfo.releaseTag : ""
        currentVersion: window.controller && window.controller.updateInfo.currentVersion
                        ? window.controller.updateInfo.currentVersion : ""
        notes: window.controller && window.controller.updateInfo.notes
               ? window.controller.updateInfo.notes : ""
        releaseUrl: window.controller && window.controller.updateInfo.releaseUrl
                    ? window.controller.updateInfo.releaseUrl : ""
        notesAreMarkdown: window.controller
                          && window.controller.updateInfo.notesAreMarkdown === true

        onSkipped: if (window.controller) window.controller.skipUpdate()
        onDownloadRequested: url => Qt.openUrlExternally(url)
        onClosed: if (window.controller) window.controller.clearUpdate()
    }

    UploadReportDialog {
        id: uploadReportDialog
    }
}
