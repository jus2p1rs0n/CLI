import QtQuick
import "."

Rectangle {
    id: card
    property color tone: "transparent"
    property color onTone: M3.c.onSurface
    property bool interactive: false
    signal clicked()
    radius: M3.rXs
    color: tone
    // 頂端一條墨線分區，取代卡片底色與陰影
    Rectangle { width: parent.width; height: 2; color: M3.ink }
    Behavior on color { ColorAnimation { duration: M3.dMed } }
    scale: hit.pressed ? 0.995 : 1
    Behavior on scale { NumberAnimation { duration: M3.dShort; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.spring } }
    StateLayer { id: hit; anchors.fill: parent; radius: card.radius; color: card.onTone; visible: card.interactive; enabled: card.interactive; onClicked: card.clicked() }
}
