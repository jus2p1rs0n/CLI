import QtQuick
import "."

// 會流動的選取水滴：換位置時前緣先到、後緣再跟上，中途被拉長變細
Item {
    id: drop
    property real to: 0               // 目標左緣
    property real span: 0             // 目標寬度
    property real h: 40
    property real cy: 0               // 垂直中心
    property bool ready: false        // 第一次定位不做動畫
    property real a: to               // 目前左緣
    property real b: to + span        // 目前右緣
    readonly property real stretch: Math.max(0, (b - a) - span)
    property int fast: 230
    property int slow: 430
    property bool rightward: true
    onToChanged: { rightward = to >= a; if (span > 0) arm.restart() }
    onSpanChanged: if (span > 0) arm.restart()
    Timer { id: arm; interval: 60; onTriggered: drop.ready = true }
    Behavior on a { enabled: drop.ready && !M3.calm; NumberAnimation { duration: drop.rightward ? drop.slow : drop.fast; easing.type: drop.rightward ? Easing.OutBack : Easing.OutCubic; easing.overshoot: 1.1 } }
    Behavior on b { enabled: drop.ready && !M3.calm; NumberAnimation { duration: drop.rightward ? drop.fast : drop.slow; easing.type: drop.rightward ? Easing.OutCubic : Easing.OutBack; easing.overshoot: 1.1 } }
    x: a; width: Math.max(1, b - a)
    height: h - Math.min(h * 0.34, stretch * 0.09)
    y: cy - height / 2
    visible: span > 0
    Milk { anchors.fill: parent; radius: height / 2; fill: M3.dropA; fill2: M3.dropB; lift: 6; rim: 0.75 }
}
