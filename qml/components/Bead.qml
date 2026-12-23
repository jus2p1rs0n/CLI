import QtQuick
import "."

// 珠子：圓形圖示＋數字＋說明，整顆可點
Card {
    id: bead
    property string icon: ""
    property string value: ""
    property string label: ""
    property string note: ""
    property bool alert: false
    implicitHeight: 66
    implicitWidth: 230
    radius: height / 2
    lift: 14
    interactive: true
    Rectangle {
        id: dot
        x: 8; anchors.verticalCenter: parent.verticalCenter
        width: parent.height - 16; height: width; radius: width / 2
        color: bead.alert ? M3.alpha(M3.c.error, 0.15) : M3.wash
        Icon { anchors.centerIn: parent; name: bead.icon; size: 23; fill: 1; color: bead.alert ? M3.c.error : M3.accent }
    }
    Text {
        id: num
        anchors.left: dot.right; anchors.leftMargin: 14; anchors.verticalCenter: parent.verticalCenter
        text: bead.value; color: M3.ink; font.pixelSize: M3.fontBase + 14; font.weight: Font.Bold
    }
    Column {
        anchors.left: num.right; anchors.leftMargin: 11; anchors.right: parent.right; anchors.rightMargin: 22; anchors.verticalCenter: parent.verticalCenter
        spacing: 1
        Text { width: parent.width; elide: Text.ElideRight; text: bead.label; color: M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
        Text { visible: text !== ""; width: parent.width; elide: Text.ElideRight; text: bead.note; color: bead.alert ? M3.c.error : M3.dim; font.pixelSize: M3.tMicro }
    }
}
