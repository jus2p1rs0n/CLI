import QtQuick
import "."

// 可點的面板；不需要點擊時直接用 Sheet
Sheet {
    id: card
    property bool interactive: false
    signal clicked()
    transform: Jelly { target: card; pressed: hit.pressed }
    StateLayer { id: hit; anchors.fill: parent; radius: card.radius; visible: card.interactive; enabled: card.interactive; onClicked: card.clicked() }
}
