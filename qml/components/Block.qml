import QtQuick
import "."

// 設定區塊：標題與動作在上，內容往下排
Sheet {
    id: b
    property alias title: head.title
    property alias desc: head.desc
    property alias actions: head.actions
    property alias spacing: col.spacing
    default property alias body: col.data
    width: parent ? parent.width : 0
    height: col.height + 44
    Column {
        id: col
        x: 28; y: 22; width: parent.width - 56; spacing: 4
        SectionTitle { id: head; visible: title !== "" }
    }
}
