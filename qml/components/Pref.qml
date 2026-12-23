import QtQuick
import "."

// 設定列：左側文字，右側控制項（預設屬性）。文字太長或視窗太窄時，控制項會換到下一行
Item {
    id: p
    property string title: ""
    property string desc: ""
    property string icon: ""
    property bool dense: false
    default property alias control: holder.data
    readonly property int lead: icon !== "" ? 40 : 0
    readonly property int need: desc !== "" ? 160 : Math.max(120, Math.min(200, name.implicitWidth + 8))      // 左側文字至少要這麼寬
    readonly property bool stacked: holder.width > 0 && width - holder.width - lead - 24 < need
    implicitHeight: stacked ? left.height + holder.height + 26 : Math.max(dense ? 46 : 58, left.height + 18, holder.height + 10)
    width: parent ? parent.width : 0
    function flash() { shine.restart() }

    Rectangle { id: glow; anchors.fill: parent; anchors.leftMargin: -12; anchors.rightMargin: -12; radius: 22; color: M3.wash; opacity: 0 }
    SequentialAnimation {
        id: shine
        loops: 2
        NumberAnimation { target: glow; property: "opacity"; to: 1; duration: 240 }
        PauseAnimation { duration: 320 }
        NumberAnimation { target: glow; property: "opacity"; to: 0; duration: 420 }
    }
    Icon { visible: p.icon !== ""; y: p.stacked ? 10 : (p.height - height) / 2; width: 26; name: p.icon; size: 22; color: M3.accent }
    Column {
        id: left
        x: p.lead; y: p.stacked ? 8 : (p.height - height) / 2
        spacing: 3
        width: p.stacked ? p.width - p.lead : Math.max(120, p.width - holder.width - p.lead - 24)
        Text { id: name; text: p.title; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold; width: parent.width; elide: Text.ElideRight }
        Text { visible: p.desc !== ""; text: p.desc; color: M3.dim; font.pixelSize: M3.tLabel; width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.2 }
    }
    Row { id: holder; x: p.stacked ? p.lead : p.width - width; y: p.stacked ? p.height - height - 8 : (p.height - height) / 2; spacing: 8 }
}
