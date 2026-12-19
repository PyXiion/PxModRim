import QtQuick
import QtQuick.Layouts

// Dialog footer strip; children are laid out in a right-aligned row.
Rectangle {
    id: root

    default property alias content: row.data

    // Hide when the dialog's own footer already places a left-aligned group and
    // its own spacer, so the row does not get a second expanding gap.
    property alias hasLeadingSpacer: leadingSpacer.visible

    implicitHeight: 56
    radius: Theme.radiusLg
    color: Theme.elevate1
    border.width: 1
    border.color: Theme.border

    // Squares the top corners so only the bottom follows the dialog's radius.
    Rectangle {
        width: parent.width
        height: Theme.radiusLg
        color: Theme.elevate1

        Rectangle { width: 1; height: parent.height; color: Theme.border }
        Rectangle { x: parent.width - 1; width: 1; height: parent.height; color: Theme.border }
        Rectangle { width: parent.width; height: 1; color: Theme.border }
    }

    RowLayout {
        id: row

        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 8

        Item {
            id: leadingSpacer
            Layout.fillWidth: true
        }
    }
}
