import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Bottom-right toast stack. Driven by QmlToastNotifier through the `model`
// property: the notifier is the list model and owns durations, hover pausing
// and the visible cap, so this file only renders its rows and reports
// dismissal, actions and hover.
Item {
    id: root

    // QmlToastNotifier, e.g. `toasts` from the app window's context.
    property var model: null
    // Kept so a model swap can release the old notifier's paused card.
    property var previousModel: null
    // The notifier id whose auto-dismiss timer the pointer holds.
    property int hoveredId: -1

    readonly property int count: stack.count

    implicitWidth: 344
    implicitHeight: stack.contentHeight
    visible: count > 0

    Accessible.role: Accessible.Notification
    Accessible.name: count + " notifications"

    onModelChanged: {
        if (previousModel && previousModel !== model && hoveredId >= 0)
            previousModel.setHovered(hoveredId, false)
        previousModel = model
        hoveredId = -1
        Qt.callLater(root.updateHovered)
    }

    function levelColor(level) {
        return level === "success" ? Theme.success
            : level === "warning" ? Theme.warning
            : level === "error" ? Theme.danger
            : Theme.primary
    }

    function levelBg(level) {
        return level === "success" ? Theme.successBg
            : level === "warning" ? Theme.warningBg
            : level === "error" ? Theme.dangerBg
            : Theme.primaryBg
    }

    component LevelIcon: Image {
        required property string level
        width: 16
        height: 16
        sourceSize.width: 16
        sourceSize.height: 16
        source: "image://icons/" + (level === "success" ? "check-circle"
            : level === "warning" ? "warning"
            : level === "error" ? "error" : "info")
            + "?color=" + encodeURIComponent(root.levelColor(level))
    }

    // Rows arrive newest first and the view lays them out bottom-up, so a push
    // adds a card at the bottom and only moves the survivors; the model's
    // insert/remove notifications keep every other delegate alive.
    ListView {
        id: stack

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: contentHeight
        interactive: false
        boundsBehavior: Flickable.StopAtBounds
        spacing: 8
        verticalLayoutDirection: ListView.BottomToTop
        model: root.model

        displaced: Transition {
            NumberAnimation { properties: "y"; duration: 140; easing.type: Easing.OutCubic }
        }

        // Rows moving under a still pointer change which card is hovered.
        onCountChanged: Qt.callLater(root.updateHovered)
        onContentHeightChanged: Qt.callLater(root.updateHovered)

        // One handler for the whole stack: a pointer hovers at most one card,
        // and a card removed while hovered cannot strand a paused timer. It
        // lives inside the view so its point is in the view's coordinates.
        HoverHandler {
            id: pointer

            onHoveredChanged: Qt.callLater(root.updateHovered)
            onPointChanged: Qt.callLater(root.updateHovered)
        }

        delegate: Rectangle {
            id: card

            required property int toastId
            required property string message
            required property string level
            required property string actionLabel

            property bool shown: false
            property bool leaving: false

            width: stack.width
            implicitHeight: layout.implicitHeight + 20
            height: implicitHeight
            radius: Theme.radiusMd
            border.width: 1
            border.color: root.levelColor(level)
            color: Theme.elevate2
            clip: true
            opacity: shown && !leaving ? 1 : 0
            // The view places the card, so the entrance slide is a transform.
            transform: Translate {
                x: card.shown && !card.leaving ? 0 : 24
                Behavior on x {
                    NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                }
            }

            Behavior on opacity {
                NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
            }

            // The close button fades the card out before the notifier drops the
            // row, so the stack does not jump.
            function leave() {
                if (leaving) return
                leaving = true
                leaveTimer.start()
            }

            Timer {
                id: leaveTimer
                interval: 140
                onTriggered: {
                    if (root.model)
                        root.model.dismiss(card.toastId)
                }
            }

            Component.onCompleted: Qt.callLater(function () {
                if (card)
                    card.shown = true
            })

            RowLayout {
                id: layout

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 26
                    Layout.alignment: Qt.AlignVCenter
                    radius: Theme.radiusSm
                    color: root.levelBg(card.level)

                    LevelIcon {
                        anchors.centerIn: parent
                        level: card.level
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 6

                    Text {
                        Layout.fillWidth: true
                        text: card.message
                        textFormat: Text.PlainText
                        color: Theme.textMain
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm
                        wrapMode: Text.Wrap
                        maximumLineCount: 5
                        elide: Text.ElideRight
                    }

                    PxButton {
                        visible: card.actionLabel.length > 0
                        enabled: !card.leaving
                        Layout.maximumWidth: parent.width
                        implicitHeight: 24
                        variant: "ghost"
                        text: card.actionLabel
                        onClicked: root.model.triggerAction(card.toastId)
                    }
                }

                PxButton {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: 24
                    implicitHeight: 24
                    enabled: !card.leaving
                    variant: "ghost"
                    iconName: "close"
                    ToolTip.text: "Dismiss"
                    onClicked: card.leave()
                }
            }
        }
    }

    function updateHovered() {
        if (!model) return
        var id = -1
        if (pointer.hovered) {
            const point = pointer.point.position
            const row = stack.indexAt(point.x, point.y + stack.contentY)
            const card = row >= 0 ? stack.itemAtIndex(row) : null
            // A card already fading out no longer owns the hover.
            if (card && !card.leaving)
                id = card.toastId
        }
        if (id === hoveredId) return
        if (hoveredId >= 0) model.setHovered(hoveredId, false)
        hoveredId = id
        if (id >= 0) model.setHovered(id, true)
    }
}
