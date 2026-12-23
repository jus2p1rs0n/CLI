import QtQuick
import "."

// 頁名在左、這一頁的動作在右
Item {
    id: ph
    property string title: ""
    property string note: ""
    property alias actions: acts.data
    width: parent ? parent.width : 0; height: 50
    Text { id: head; x: 8; anchors.verticalCenter: parent.verticalCenter; text: ph.title; color: M3.ink; font.pixelSize: M3.tHeadline; font.weight: Font.Bold }
    Text {
        anchors.left: head.right; anchors.leftMargin: 14; anchors.right: acts.left; anchors.rightMargin: 16
        anchors.baseline: head.baseline
        text: ph.note; color: M3.dim; font.pixelSize: M3.tLabel; elide: Text.ElideRight
    }
    Row { id: acts; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 8 }
}
