import QtQuick
import "."

// 展開／收起一段內容：高度與透明度一起變，不裁切，所以影子不會被切掉
Item {
    id: u
    property bool shown: false
    default property alias content: inner.data
    width: parent ? parent.width : 0
    height: inner.childrenRect.height * v
    property real v: shown ? 1 : 0
    Behavior on v { NumberAnimation { duration: u.shown ? M3.dMed : M3.dShort * 1.3; easing.type: Easing.OutCubic } }
    visible: v > 0.01
    Item { id: inner; width: parent.width; height: childrenRect.height; opacity: Math.max(0, u.v * 2 - 1); y: (1 - u.v) * -14; enabled: u.shown }
}
