import QtQuick
import "."

// 一排色票；custom = 旁邊再放一格自訂色碼
Row {
    id: sw
    property var colors: []
    property string current: ""
    property bool custom: true
    signal picked(string color)
    spacing: 4
    Repeater {
        model: sw.colors
        delegate: Item {
            id: dot
            required property var modelData
            readonly property bool on: sw.current.toLowerCase() === String(modelData).toLowerCase()
            width: 36; height: 36; anchors.verticalCenter: parent.verticalCenter
            activeFocusOnTab: true
            Keys.onSpacePressed: sw.picked(dot.modelData)
            Rectangle { anchors.fill: parent; radius: 18; color: "transparent"; border.width: 2; border.color: M3.accent; opacity: dot.on ? 1 : 0; scale: dot.on ? 1 : 0.7; Behavior on scale { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutBack } } }
            Rectangle {
                anchors.centerIn: parent; width: 26; height: 26; radius: 13; color: dot.modelData
                border.width: 1; border.color: M3.alpha(M3.ink, 0.12)
                scale: hit.pressed ? 0.88 : hit.containsMouse && !dot.on ? 1.12 : 1
                Behavior on scale { NumberAnimation { duration: M3.dShort } }
            }
            MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: sw.picked(dot.modelData) }
            FocusRing {}
        }
    }
    Item { visible: sw.custom; width: 4; height: 1 }
    HexField { visible: sw.custom; anchors.verticalCenter: parent.verticalCenter; value: sw.current; onPicked: (c) => sw.picked(c) }
}
