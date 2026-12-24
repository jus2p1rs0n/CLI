import QtQuick
import "."

// 某一版改了什麼：新增、改進、修正各一組，更新紀錄和更新後的提示共用
Column {
    id: c
    property var entry: ({})
    width: parent ? parent.width : 0
    spacing: 14
    Repeater {
        model: [{ k: "new", t: "新增", i: "add_circle" }, { k: "better", t: "改進", i: "auto_awesome" }, { k: "fixed", t: "修正", i: "build" }]
        Column {
            id: g
            required property var modelData
            readonly property var items: c.entry && c.entry[modelData.k] ? c.entry[modelData.k] : []
            readonly property color tone: modelData.k === "new" ? M3.c.success : modelData.k === "better" ? M3.accent : M3.c.tertiary
            visible: items.length > 0
            width: c.width; spacing: 7
            Row {
                spacing: 7
                Icon { name: g.modelData.i; size: 18; fill: 1; color: g.tone; anchors.verticalCenter: parent.verticalCenter }
                Text { text: g.modelData.t; color: M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
            }
            Repeater {
                model: g.items
                Item {
                    id: li
                    required property string modelData
                    width: g.width; height: words.height
                    Rectangle { x: 7; y: 8; width: 5; height: 5; radius: 2.5; color: g.tone }
                    Text { id: words; x: 25; width: parent.width - 25; wrapMode: Text.Wrap; text: li.modelData; color: M3.ink; font.pixelSize: M3.tLabel; lineHeight: 1.3 }
                }
            }
        }
    }
}
