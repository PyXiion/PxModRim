import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Bottom-right toast stack. Driven by QmlToastNotifier through the `model`
// property: the notifier owns durations, hover pausing and the visible cap, so
// this file only renders `model` and reports dismissal, actions and hover.
Item {
    id: root

    // QmlToastNotifier, e.g. `model: toasts` from the app window's context.
    property var model: null

    readonly property int count: model ? model.toasts.length : 0

    implicitWidth: 344
    implicitHeight: stack.contentHeight
    visible: count > 0

    Accessible.role: Accessible.Notification
    Accessible.name: count + " notifications"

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

    // A non-interactive list so a model removal (auto-dismiss, overflow) glides
    // the remaining cards into place instead of jumping.
    ListView {
        id: stack

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: contentHeight
        interactive: false
        boundsBehavior: Flickable.StopAtBounds
        spacing: 8
        model: root.model ? root.model.toasts : []

        // One handler for the whole stack: a pointer hovers at most one card,
        // and a card removed while hovered cannot strand a paused timer.
        property int hoveredId: -1

        HoverHandler {
            id: pointer

            onHoveredChanged: stack.updateHovered()
            onPointChanged: stack.updateHovered()
        }

        function updateHovered() {
            if (!root.model) return
            var id = -1
            if (pointer.hovered) {
                const point = pointer.point.position
                const at = stack.indexAt(point.x, point.y + stack.contentY)
                if (at >= 0 && at < root.model.toasts.length)
                    id = root.model.toasts[at].id
            }
            if (id === stack.hoveredId) return
            if (stack.hoveredId >= 0) root.model.setHovered(stack.hoveredId, false)
            stack.hoveredId = id
            if (id >= 0) root.model.setHovered(id, true)
        }

        displaced: Transition {
            NumberAnimation { properties: "y"; duration: 140; easing.type: Easing.OutCubic }
        }

        delegate: Rectangle {
            id: card

            required property var modelData

            // The notifier keeps the oldest entry first, so the newest card
            // lands at the bottom of the stack.
            property bool shown: false
            property bool leaving: false

            width: stack.width
            height: layout.implicitHeight + 20
            radius: Theme.radiusMd
            border.width: 1
            border.color: root.levelColor(modelData.level)
            color: Theme.elevate2
            clip: true
            opacity: shown && !leaving ? 1 : 0
            x: shown && !leaving ? 0 : 24

            Behavior on opacity {
                NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
            }
            Behavior on x {
                NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
            }

            // The close button fades the card out before the notifier drops the
            // entry, so the stack does not jump.
            function leave() {
                if (leaving) return
                leaving = true
                leaveTimer.start()
            }

            Timer {
                id: leaveTimer
                interval: 140
                onTriggered: root.model.dismiss(card.modelData.id)
            }

            Component.onCompleted: Qt.callLater(function () { card.shown = true })

            RowLayout {
                id: layout

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                anchors.topMargin: 10
                anchors.bottomMargin: 10
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 26
                    Layout.alignment: Qt.AlignVCenter
                    radius: Theme.radiusSm
                    color: root.levelBg(card.modelData.level)

                    LevelIcon {
                        anchors.centerIn: parent
                        level: card.modelData.level
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 6

                    Text {
                        Layout.fillWidth: true
                        text: card.modelData.message
                        color: Theme.textMain
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm
                        wrapMode: Text.Wrap
                        maximumLineCount: 5
                        elide: Text.ElideRight
                    }

                    PxButton {
                        visible: (card.modelData.actionLabel || "").length > 0
                        implicitHeight: 24
                        variant: "ghost"
                        text: card.modelData.actionLabel || ""
                        onClicked: root.model.triggerAction(card.modelData.id)
                    }
                }

                PxButton {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: 24
                    implicitHeight: 24
                    variant: "ghost"
                    iconName: "close"
                    ToolTip.text: "Dismiss"
                    onClicked: card.leave()
                }
            }
        }
    }
}
