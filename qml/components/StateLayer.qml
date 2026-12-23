import QtQuick
import "."

// 滑過與按下時的淡色層
MouseArea {
    id: root
    property color color: M3.ink
    property real radius: 0
    property bool disabled: false
    hoverEnabled: true
    enabled: !disabled
    cursorShape: Qt.PointingHandCursor
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: root.color
        opacity: root.pressed ? 0.12 : (root.containsMouse ? 0.07 : 0)
        Behavior on opacity { NumberAnimation { duration: M3.dShort } }
    }
}
