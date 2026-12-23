import QtQuick
import "."

// 面板：乳白面＋內容。glint = 滑鼠附近有一圈淡光
Item {
    id: sheet
    property alias radius: face.radius
    property alias fill: face.fill
    property alias lift: face.lift
    property bool glint: false
    default property alias content: inner.data

    Milk { id: face; anchors.fill: parent; spot: hover.at; glow: hover.on; }
    HoverHandler {
        id: hover
        enabled: sheet.glint && !M3.calm
        property vector2d at: Qt.vector2d(point.position.x, point.position.y)
        property real on: hovered ? 1 : 0
        Behavior on on { NumberAnimation { duration: 220 } }
    }
    Item { id: inner; anchors.fill: parent }
}
