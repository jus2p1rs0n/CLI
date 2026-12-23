import QtQuick
import "."

// 分段選擇：選取的水滴會流到新的位置。只負責通知，選到哪一個由外面的狀態決定
Rectangle {
    id: seg
    property var model: []
    property int currentIndex: 0
    property bool small: false
    property var xs: []
    property var ws: []
    signal picked(int index)
    function reg(i, x, w) { var a = xs.slice(), b = ws.slice(); a[i] = x; b[i] = w; xs = a; ws = b }
    implicitHeight: small ? 34 : 42
    implicitWidth: row.implicitWidth + 8
    radius: height / 2
    color: M3.well
    activeFocusOnTab: true
    Keys.onLeftPressed: if (currentIndex > 0) picked(currentIndex - 1)
    Keys.onRightPressed: if (currentIndex < model.length - 1) picked(currentIndex + 1)
    Droplet {
        to: 4 + (seg.xs[seg.currentIndex] !== undefined ? seg.xs[seg.currentIndex] : 0)
        span: seg.ws[seg.currentIndex] !== undefined ? seg.ws[seg.currentIndex] : 0
        h: seg.height - 8; cy: seg.height / 2
    }
    Row {
        id: row
        x: 4; y: 4; height: parent.height - 8
        Repeater {
            model: seg.model
            delegate: Item {
                width: lbl.implicitWidth + (seg.small ? 24 : 32); height: row.height
                onXChanged: seg.reg(index, x, width)
                onWidthChanged: seg.reg(index, x, width)
                Component.onCompleted: seg.reg(index, x, width)
                Text {
                    id: lbl; anchors.centerIn: parent; text: modelData; font.pixelSize: seg.small ? M3.tLabel : M3.tBody; font.weight: Font.Bold
                    color: index === seg.currentIndex ? M3.accentInk : M3.dim
                    Behavior on color { ColorAnimation { duration: M3.dMed } }
                }
                StateLayer { anchors.fill: parent; radius: height / 2; onClicked: seg.picked(index) }
            }
        }
    }
    FocusRing {}
}
