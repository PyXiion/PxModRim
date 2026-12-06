import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: control

    // "secondary" | "primary" | "success" | "warning" | "danger" (soft, fills on
    // hover) | "dangerSolid" | "ghost"
    property string variant: "secondary"
    // Name from the image://icons provider; icon-only when text is empty.
    property string iconName: ""
    property real iconRotation: 0
    // Per-corner override, so joined buttons can square off their seam.
    property real topLeftRadius: Theme.radiusMd
    property real topRightRadius: Theme.radiusMd
    property real bottomLeftRadius: Theme.radiusMd
    property real bottomRightRadius: Theme.radiusMd

    readonly property bool isPrimary: variant === "primary"
    readonly property bool isSuccess: variant === "success"
    readonly property bool isDangerSolid: variant === "dangerSolid"
    readonly property bool isDanger: variant === "danger"
    readonly property bool isWarning: variant === "warning"
    readonly property bool isGhost: variant === "ghost"
    readonly property bool isSolid: isPrimary || isSuccess || isDangerSolid
    readonly property bool iconOnly: text.length === 0 && iconName.length > 0
    // Hover hint rendered by PxToolTip's loader below. Never Qt Quick
    // Controls' attached tooltip properties: on Qt 6.12 those spawn a second,
    // unstyled tooltip.
    property string tooltip: ""

    implicitHeight: 32
    implicitWidth: iconOnly ? 32 : Math.max(implicitBackgroundWidth + leftInset + rightInset,
                                            implicitContentWidth + leftPadding + rightPadding)
    leftPadding: iconOnly ? 8 : 12
    rightPadding: leftPadding
    topPadding: 0
    bottomPadding: 0
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSizeMd
    font.weight: isSolid ? Font.DemiBold : Font.Medium

    HoverHandler { cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor }

    Keys.onReturnPressed: event => {
        if (control.enabled) {
            control.animateClick()
            event.accepted = true
        } else {
            event.accepted = false
        }
    }
    Keys.onEnterPressed: event => {
        if (control.enabled) {
            control.animateClick()
            event.accepted = true
        } else {
            event.accepted = false
        }
    }

    // Optional override for the icon/text colour (e.g. warning-tinted Save).
    property color iconColor: "transparent"

    readonly property color foreground: iconColor.a > 0 ? iconColor
        : isSolid ? Theme.onAccent
        : (isDanger || isWarning) && hovered ? Theme.onAccent
        : isDanger ? Theme.danger
        : isWarning ? Theme.warning
        : hovered ? Theme.textMain
        : Theme.textMuted

    Accessible.name: text.length > 0 ? text : tooltip

    Loader {
        active: control.hovered && control.tooltip.length > 0
        sourceComponent: PxToolTip {
            parent: control
            visible: true
            text: control.tooltip
        }
    }

    contentItem: Item {
        implicitWidth: content.implicitWidth
        implicitHeight: content.implicitHeight
        opacity: control.enabled ? 1 : Theme.disabledOpacity

        RowLayout {
            id: content
            anchors.centerIn: parent
            spacing: 6
            // Text buttons shrink with the button; icon-only ones keep their
            // icon size and overflow the padding instead of squeezing it.
            width: control.text.length > 0 ? Math.min(implicitWidth, parent.width)
                                           : implicitWidth

            Image {
                visible: control.iconName.length > 0
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                Layout.alignment: Qt.AlignVCenter
                sourceSize.width: 16
                sourceSize.height: 16
                rotation: control.iconRotation
                source: visible ? "image://icons/" + control.iconName + "?color=" + encodeURIComponent(control.foreground) : ""
            }

            Text {
                visible: control.text.length > 0
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                text: control.text
                font: control.font
                color: control.foreground
                elide: Text.ElideRight
            }
        }
    }

    background: Rectangle {
        implicitWidth: 32
        implicitHeight: 32
        topLeftRadius: control.topLeftRadius
        topRightRadius: control.topRightRadius
        bottomLeftRadius: control.bottomLeftRadius
        bottomRightRadius: control.bottomRightRadius
        opacity: control.enabled ? 1 : Theme.disabledOpacity
        color: {
            if (control.isPrimary)
                return control.down || control.hovered ? Theme.primaryHover : Theme.primary
            if (control.isSuccess)
                return control.down || control.hovered ? Theme.successHover : Theme.success
            if (control.isDangerSolid)
                return control.down || control.hovered ? Theme.dangerHover : Theme.danger
            if (control.isDanger)
                return control.down || control.hovered ? Theme.danger : Theme.dangerBg
            if (control.isWarning)
                return control.down || control.hovered ? Theme.warning : Theme.warningBg
            if (control.isGhost)
                return control.down || control.hovered ? Theme.elevate3 : "transparent"
            return control.down || control.hovered ? Theme.elevate4 : Theme.elevate3
        }
        border.width: 1
        border.color: {
            if (control.visualFocus)
                return Theme.primary
            if (control.isPrimary)
                return control.hovered ? Theme.primaryHover : Theme.primary
            if (control.isSuccess)
                return control.hovered ? Theme.successHover : Theme.success
            if (control.isDangerSolid)
                return control.hovered ? Theme.dangerHover : Theme.danger
            if (control.isDanger)
                return Theme.danger
            if (control.isWarning)
                return Theme.warning
            if (control.isGhost)
                return control.hovered ? Theme.border : "transparent"
            return control.hovered ? Theme.elevate4 : Theme.border
        }

        Behavior on color { ColorAnimation { duration: 100 } }
    }
}
