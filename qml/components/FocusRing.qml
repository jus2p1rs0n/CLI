import QtQuick
import "."

// 用 Tab 鍵走到這個元件時的外圈（滑鼠點擊不會出現）
Rectangle {
    property real r: parent ? parent.height / 2 : 0
    anchors.fill: parent; anchors.margins: -4
    radius: r + 4
    color: "transparent"
    border.width: 2; border.color: M3.accent
    visible: parent.activeFocus
}
