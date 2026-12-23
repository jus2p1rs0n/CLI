import QtQuick
import "."

// 區塊標題：左側標題與說明，右側放動作（預設屬性）
Item {
    id: st
    property string title: ""
    property string desc: ""
    property string icon: ""
    property int size: M3.tBodyLg + 1
    default property alias actions: rightRow.data
    implicitHeight: Math.max(36, left.height)
    width: parent ? parent.width : 0
    Row {
        id: left
        anchors.verticalCenter: parent.verticalCenter
        spacing: 12
        Icon { visible: st.icon !== ""; name: st.icon; size: 24; fill: 1; color: M3.accent; anchors.verticalCenter: parent.verticalCenter }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Text { text: st.title; color: M3.ink; font.pixelSize: st.size; font.weight: Font.Bold }
            Text {
                visible: st.desc !== ""
                width: Math.min(implicitWidth, st.width - rightRow.width - (st.icon !== "" ? 52 : 16))
                text: st.desc; color: M3.dim; font.pixelSize: M3.tLabel; wrapMode: Text.WordWrap; lineHeight: 1.2
            }
        }
    }
    Row { id: rightRow; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 8 }
}
