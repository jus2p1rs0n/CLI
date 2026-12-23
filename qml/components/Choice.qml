import QtQuick
import "."

// 多選一的膠囊，放不下會換行。model 可以是字串，或 { t: 顯示文字, v: 值, icon, font }
Flow {
    id: ch
    property var model: []
    property var current
    signal picked(var value)
    spacing: 6
    Repeater {
        model: ch.model
        delegate: Rectangle {
            id: pill
            required property var modelData
            readonly property var v: modelData.v !== undefined ? modelData.v : modelData
            readonly property bool on: ch.current === v
            width: row.width + 30; height: 36; radius: 18
            color: on ? M3.wash : M3.well
            activeFocusOnTab: true
            Keys.onSpacePressed: ch.picked(v)
            Behavior on color { ColorAnimation { duration: M3.dShort } }
            transform: Jelly { target: pill; pressed: hit.pressed }
            Row {
                id: row
                anchors.centerIn: parent; spacing: 6
                Icon { visible: pill.modelData.icon !== undefined; name: pill.modelData.icon || ""; size: 18; color: pill.on ? M3.accent : M3.dim; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: pill.modelData.t !== undefined ? pill.modelData.t : pill.modelData
                    color: pill.on ? M3.accent : M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold
                    font.family: pill.modelData.font || M3.round
                }
            }
            StateLayer { id: hit; anchors.fill: parent; radius: 18; onClicked: ch.picked(pill.v) }
            FocusRing {}
        }
    }
}
