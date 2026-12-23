import QtQuick
import "."

// 圖示的說明泡泡：滑過停一下才出現；太靠近視窗上緣就改出現在下方，太靠右就往左縮
Item {
    id: tip
    property string text: ""
    property bool shown: false
    property bool below: false
    property real nudge: 0
    anchors.fill: parent
    z: 60
    opacity: 0
    visible: opacity > 0.01
    onShownChanged: {
        if (shown && text !== "") wait.restart()
        else { wait.stop(); opacity = 0 }
    }
    Behavior on opacity { NumberAnimation { duration: M3.dShort } }
    Timer {
        id: wait; interval: 380
        onTriggered: {
            var p = tip.mapToItem(null, 0, 0), root = tip.Window.width
            tip.below = p.y < 62
            var half = bubble.width / 2, mid = p.x + tip.width / 2
            tip.nudge = Math.max(8 + half - mid, Math.min(0, root - 8 - half - mid))
            tip.opacity = 1
        }
    }
    Rectangle {
        id: bubble
        x: (parent.width - width) / 2 + tip.nudge
        y: tip.below ? parent.height + 9 : -height - 9
        width: label.implicitWidth + 24; height: 30; radius: 15
        color: M3.c.inverseSurface
        Text { id: label; anchors.centerIn: parent; text: tip.text; color: M3.c.inverseOnSurface; font.pixelSize: M3.tMicro }
    }
}
