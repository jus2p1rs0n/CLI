import QtQuick
import "."

// 圓形圖示鈕
Item {
    id: ib
    property string icon: ""
    property string tip: ""
    property int size: 40
    property int iconSize: Math.round(size * 0.5)
    property bool active: false
    property bool danger: false
    property color tone: "transparent"
    property color color: danger && (active || hovered) ? M3.c.error : active ? M3.accent : M3.dim     // 刪除鈕滑過才變紅
    readonly property bool hovered: layer.containsMouse
    signal clicked()
    implicitWidth: size
    implicitHeight: size
    opacity: enabled ? 1 : 0.4
    activeFocusOnTab: true
    Keys.onSpacePressed: ib.clicked()
    Keys.onReturnPressed: ib.clicked()

    Item {
        anchors.fill: parent
        transform: Jelly { target: ib; pressed: layer.pressed }
        Rectangle {
            anchors.fill: parent; radius: height / 2
            color: ib.active ? (ib.danger ? M3.alpha(M3.c.error, 0.16) : M3.wash) : ib.tone
            Behavior on color { ColorAnimation { duration: M3.dShort } }
        }
        Icon { anchors.centerIn: parent; name: ib.icon; size: ib.iconSize; fill: ib.active ? 1 : 0; color: ib.color }
        StateLayer { id: layer; anchors.fill: parent; radius: height / 2; onClicked: ib.clicked() }
    }
    FocusRing {}
    Tip { text: ib.tip; shown: layer.containsMouse && !layer.pressed }
}
