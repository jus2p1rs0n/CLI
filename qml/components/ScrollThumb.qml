import QtQuick
import "."

// 捲動位置：捲動或滑鼠靠近右緣時出現，可以直接拖
Item {
    id: th
    property Flickable target: null
    property real topGap: 0
    property real bottomGap: 0
    readonly property real room: height - bar.height
    readonly property real part: target ? target.visibleArea.heightRatio : 1
    anchors.right: parent ? parent.right : undefined
    y: topGap; width: 16; height: (parent ? parent.height : 0) - topGap - bottomGap
    visible: part < 0.995
    z: 40
    opacity: hit.containsMouse || hit.pressed ? 1 : (target && target.moving) || linger.running ? 0.75 : 0
    Behavior on opacity { NumberAnimation { duration: M3.dMed } }
    Connections { target: th.target; function onContentYChanged() { linger.restart() } }
    Timer { id: linger; interval: 700 }
    Rectangle {
        id: bar
        anchors.right: parent.right; anchors.rightMargin: 4
        width: hit.containsMouse || hit.pressed ? 8 : 5; radius: width / 2
        height: Math.max(40, th.height * th.part)
        y: th.target ? th.room * Math.max(0, Math.min(1, th.target.visibleArea.yPosition / Math.max(0.0001, 1 - th.part))) : 0
        color: M3.alpha(M3.accent, 0.62)
        Behavior on width { NumberAnimation { duration: M3.dShort } }
    }
    MouseArea {
        id: hit
        property real grab: 0
        anchors.fill: parent; hoverEnabled: true; preventStealing: true
        function follow(my) {
            var f = th.target, k = Math.max(0, Math.min(1, (my - grab) / Math.max(1, th.room)))
            f.contentY = f.originY - f.topMargin + k * (f.contentHeight + f.topMargin + f.bottomMargin - f.height)
        }
        onPressed: (m) => { grab = m.y >= bar.y && m.y <= bar.y + bar.height ? m.y - bar.y : bar.height / 2; follow(m.y) }
        onPositionChanged: (m) => { if (pressed) follow(m.y) }
    }
}
